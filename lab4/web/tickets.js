export const stages = ["Ruošiamasi", "Prekyba vyksta", "Vartai atidaryti", "Renginys baigėsi", "Atšaukta"];
export const labels = {
    openSales: "Pradėti prekybą", openGates: "Atidaryti vartus", cancelEvent: "Atšaukti renginį",
    finishEvent: "Užbaigti renginį", withdraw: "Atsiimti pajamas", buyTicket: "Pirkti bilietą",
    checkIn: "Pažymėti įėjimą", refund: "Susigrąžinti pinigus",
};
const errors = {
    NotOrganizer: "Šį veiksmą gali atlikti tik organizatorius.",
    NotInspector: "Patikrą gali atlikti tik kontrolierius.",
    WrongState: "Renginio etapas pasikeitė. Patikrinkite būseną.",
    WrongPayment: "Suma turi tiksliai atitikti bilieto kainą.",
    SoldOut: "Visi bilietai parduoti.", StaffCannotBuy: "Darbuotojai negali pirkti bilietų.",
    AlreadyHasTicket: "Ši paskyra jau turi bilietą.", NoValidTicket: "Adresas neturi galiojančio bilieto.",
    AlreadyWithdrawn: "Pajamos jau išmokėtos.", TransferFailed: "Nepavyko pervesti ETH.",
};

export function describeError(error, abi) {
    if (error.code === 4001 || error.code === "ACTION_REJECTED") return "Veiksmas atmestas piniginėje.";
    if (error.code === -32002) return "Patikrinkite jau atvertą MetaMask užklausą.";
    if (error.code === 4900) return "Piniginė atsijungė. Patikrinkite ryšį.";
    if (error instanceof UserError) return error.message;
    for (const data of [error.data, error.data?.data, error.data?.originalError?.data, error.error?.data]) {
        if (typeof data !== "string") continue;
        try {
            const parsed = abi.parseError(data);
            if (errors[parsed?.name]) return errors[parsed.name];
        } catch { /* Ne kiekviena RPC klaida turi ABI duomenis. */ }
    }
    return "Užklausa nepavyko. Patikrinkite vietinį mazgą, paskyrą ir sutarties adresą.";
}

export class UserError extends Error {}

export function actions({ role, state, ticket, sold, capacity, withdrawn }) {
    if (role === "Organizatorius") {
        return [["openSales", "cancelEvent"], ["openGates", "cancelEvent"], ["finishEvent"],
            withdrawn ? [] : ["withdraw"], []][state] ?? [];
    }
    if (role === "Kontrolierius" && state === 2) return ["checkIn"];
    if (role === "Lankytojas") {
        if (state === 1 && ticket === 0 && sold < capacity) return ["buyTicket"];
        if (state === 4 && ticket === 1) return ["refund"];
    }
    return [];
}

// C++ diegimas išsaugo ABI atskirai, o JavaScript diegimas įrašo jį prie adreso.
export async function loadDeployment(request = fetch) {
    const response = await request("./contract.json", { cache: "no-store" });
    if (!response.ok) throw new UserError("Trūksta contract.json. Įdiekite sutartį ir atnaujinkite puslapį.");
    const config = await response.json();
    if (config.abi === undefined) {
        const artifact = await request("./Tickets.json", { cache: "no-store" });
        if (!artifact.ok) throw new UserError("Trūksta Tickets.json. Pakartokite C++ diegimą.");
        config.abi = (await artifact.json()).abi;
    }
    if (!Array.isArray(config.abi) || !config.abi.length) {
        throw new UserError("Nerasta sutarties ABI. Patikrinkite diegimo failus.");
    }
    return config;
}

export function client(wallet, config, ethers) {
    if (Number(config.chainId) !== 31337 || !ethers.isAddress(config.address)) {
        throw new UserError("Reikia vietinės sutarties. Pakartokite diegimą.");
    }
    const abi = new ethers.Interface(config.abi);
    const to = ethers.getAddress(config.address);
    const rpc = (method, ...params) => wallet.request({ method, params });

    async function identity() {
        const chain = Number(await rpc("eth_chainId"));
        if (chain !== 31337) throw new UserError("Tinklo ID " + chain + ". MetaMask pasirinkite Hardhat 31337.");
        const [account] = await rpc("eth_accounts");
        return account ? ethers.getAddress(account) : null;
    }

    async function read(name, ...args) {
        const data = abi.encodeFunctionData(name, args);
        const result = await rpc("eth_call", { to, data }, "latest");
        return abi.decodeFunctionResult(name, result)[0];
    }

    async function snapshot() {
        const account = await identity();
        if (await rpc("eth_getCode", to, "latest") === "0x") {
            throw new UserError("Šiuo adresu sutarties nėra. Įdiekite iš naujo ir atnaujinkite puslapį.");
        }
        const [organizer, inspector, price, capacity, sold, state, withdrawn, ticket, balance] = await Promise.all([
            ...["organizer", "inspector", "price", "capacity", "sold", "state", "withdrawn"].map(name => read(name)),
            account ? read("tickets", account) : 0n, rpc("eth_getBalance", to, "latest"),
        ]);
        const role = !account ? "Svečias" : account === organizer ? "Organizatorius"
            : account === inspector ? "Kontrolierius" : "Lankytojas";
        return { account, role, organizer, inspector, price, capacity, sold, state: Number(state),
            withdrawn, ticket: Number(ticket), balance: BigInt(balance) };
    }

    async function send(view, name, visitor, progress, active) {
        if (!view.account || !actions(view).includes(name)) throw new UserError("Veiksmas nepasiekiamas.");
        const args = [];
        if (name === "checkIn") {
            if (!ethers.isAddress(visitor) || visitor === ethers.ZeroAddress) throw new UserError("Patikrinkite lankytojo adresą.");
            const ticket = await read("tickets", visitor);
            if (ticket !== 1n) throw new UserError(ticket === 2n ? "Bilietas jau panaudotas." : errors.NoValidTicket);
            args.push(visitor);
        }
        const tx = { from: view.account, to, data: abi.encodeFunctionData(name, args) };
        if (name === "buyTicket") tx.value = ethers.toQuantity(view.price);
        await rpc("eth_call", tx, "latest");
        if (await identity() !== view.account || !active()) throw new UserError("Paskyra arba tinklas pasikeitė.");
        progress("wallet");
        const hash = await rpc("eth_sendTransaction", tx);
        progress("submitted", hash);
        for (let attempt = 0; attempt < 120 && active(); ++attempt) {
            const receipt = await rpc("eth_getTransactionReceipt", hash);
            if (receipt) {
                if (Number(receipt.status) !== 1) throw new UserError("Sutartis atmetė transakciją. " + hash);
                progress("confirmed", hash, BigInt(receipt.gasUsed));
                return;
            }
            await new Promise(resolve => setTimeout(resolve, 1000));
        }
        throw new UserError("Patvirtinimas dar negautas. Prieš kartodami patikrinkite MetaMask. " + hash);
    }
    return { snapshot, send, abi };
}
