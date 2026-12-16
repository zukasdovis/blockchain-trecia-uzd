import { actions, client, describeError, labels, loadDeployment, stages, UserError } from "./tickets.js";

const $ = id => document.getElementById(id);
const show = (id, value) => { $(id).textContent = value; };
// Kelių plėtinių naršyklėje (pvz., Brave) pirmenybė teikiama MetaMask per EIP-6963.
let wallet;
function announced(event) {
    if (event.detail?.info?.rdns === "io.metamask") wallet = event.detail.provider;
}
window.addEventListener("eip6963:announceProvider", announced);
window.dispatchEvent(new Event("eip6963:requestProvider"));
const eth = value => window.ethers.formatEther(value).replace(".", ",") + " ETH";
let api, view, config, revision = 0, pending = false, loading = false;

for (let i = 0; i < 34; i++) {
    const path = document.createElementNS("http://www.w3.org/2000/svg", "path");
    const y = 257 + i * 6;
    path.setAttribute("d", "M-8 " + y + " q130 " + (-151+i*4) + " 285 8 t380 -55 V550 H-8Z");
    $("waves").append(path);
}

function message(text, type = "") {
    show("message", text);
    $("message").className = type;
}

function clear() {
    view = null;
    $("actions").replaceChildren();
    $("visitorLabel").hidden = true;
    $("visitor").value = "";
    $("stage").removeAttribute("data-state");
    $("fill").style.width = "0";
    for (const id of ["price", "sold", "account", "organizer", "inspector", "balance"]) show(id, "—");
    show("stage", "Renginio būsena");
    show("role", "Jūsų paskyra");
    show("ticket", "Prijunkite piniginę");
    show("hint", "Pasirinkite bandomąją paskyrą vietiniame Hardhat tinkle.");
    show("connect", "Prijungti MetaMask");
    show("network", "Reikia Hardhat 31337");
    $("connect").disabled = !wallet;
}

function render(v) {
    show("network", "Hardhat · 31337");
    show("stage", stages[v.state]);
    $("stage").dataset.state = v.state;
    show("price", eth(v.price));
    $("price").title = v.price + " wei";
    show("sold", v.sold + " / " + v.capacity);
    $("fill").style.width = (v.sold * 100n / v.capacity) + "%";
    for (const id of ["account", "inspector", "organizer"]) show(id, v[id] || "—");
    show("balance", eth(v.balance));
    show("role", v.role);
    show("connect", v.account ? v.account.slice(0, 6) + "…" + v.account.slice(-4) : "Prijungti MetaMask");
    $("connect").disabled = Boolean(v.account);
    let title = "Prijunkite piniginę";
    let hint = "MetaMask pasirinkite bandomąją paskyrą.";
    if (v.role === "Organizatorius") {
        title = v.withdrawn ? "Pajamos išmokėtos" : "Renginio valdymas";
        hint = ["Pradėkite prekybą arba atšaukite renginį.", "Atidarius vartus prekyba baigsis ir renginio atšaukti nebegalėsite.",
            "Užbaikite renginį, kai baigsis įleidimas.", "Sutarties balansas – " + eth(v.balance) + ".",
            "Bilietų savininkai gali atsiimti sumokėtą kainą."][v.state];
    } else if (v.role === "Kontrolierius") {
        title = "Įėjimo patikra";
        hint = v.state === 2 ? "Patikrinkite lankytojo tapatybę ir jo piniginės adresą." : "Bilietus galima žymėti tik atidarius vartus.";
    } else if (v.account) {
        title = ["Bilieto neturite", "Bilietas galioja", "Bilietas panaudotas", "Pinigai grąžinti"][v.ticket];
        if (v.ticket === 1 && v.state >= 3) title = v.state === 4 ? "Galimas grąžinimas" : "Bilietas nebegalioja";
        hint = ["Prekyba dar neprasidėjo.", v.ticket ? "Vienai paskyrai skirtas vienas bilietas." :
            v.sold === v.capacity ? "Visi bilietai parduoti." : "Vienas bilietas paskyrai. Tinklo mokestis skaičiuojamas atskirai.",
            v.ticket === 1 ? "Parodykite savo paskyros adresą kontrolieriui." : "Prekyba baigėsi.",
            "Renginys baigėsi.", v.ticket === 1 ? "Atsiimkite " + eth(v.price) + " į pirkėjo paskyrą." : "Renginys atšauktas."][v.state];
    }
    show("ticket", title);
    show("hint", hint);
    const allowed = actions(v);
    $("visitorLabel").hidden = !allowed.includes("checkIn");
    $("actions").replaceChildren();
    for (const name of allowed) {
        const button = document.createElement("button");
        button.textContent = labels[name] + (name === "buyTicket" ? " · " + eth(v.price) : "");
        if (name === "cancelEvent") button.className = "cancel";
        button.onclick = () => submit(name);
        $("actions").append(button);
    }
}

async function refresh(quiet = false, forceRender = false) {
    if (!api || pending || loading) return;
    const token = revision;
    loading = true;
    try {
        const next = await api.snapshot();
        if (token !== revision) return;
        if (!quiet || !view && $("message").className === "error" && $("network").textContent === "Reikia Hardhat 31337") message("");
        if (view?.account !== next.account || next.state !== 2) $("visitor").value = "";
        if (forceRender || !view || Object.keys(next).some(key => next[key] !== view[key])) render(next);
        view = next;
    } catch (error) {
        if (token !== revision) return;
        clear();
        message(describeError(error, api.abi), "error");
    } finally {
        if (token === revision) loading = false;
    }
}

async function submit(name) {
    if (pending || !view) return;
    if (name === "cancelEvent" && !confirm("Atšaukti renginį? Lankytojai galės susigrąžinti pinigus. Veiksmo atšaukti negalėsite.")) return;
    const token = ++revision;
    const active = () => revision === token;
    pending = true;
    loading = false;
    for (const item of $("actions").children) item.disabled = true;
    $("visitor").disabled = true;
    $("refresh").disabled = true;
    message("Tikrinama sutartis…");
    try {
        await api.send(view, name, $("visitor").value.trim(), (step, hash, gas) => {
            if (!active()) return;
            if (step === "wallet") message("Patvirtinkite veiksmą MetaMask piniginėje.");
            if (step === "submitted") message("Transakcija pateikta. Laukiama kvito. " + hash);
            if (step === "confirmed") {
                message("Patvirtinta · " + gas + " gas · " + hash, "ok");
                $("visitor").value = "";
            }
        }, active);
    } catch (error) {
        if (active()) message(describeError(error, api.abi), "error");
    } finally {
        if (active()) {
            pending = false;
            $("refresh").disabled = $("visitor").disabled = false;
            // Keep the inspector identity for a retry, but rebuild the disabled buttons.
            $("actions").replaceChildren();
            await refresh(true, true);
        }
    }
}

function changed() {
    ++revision;
    loading = pending = false;
    $("refresh").disabled = $("visitor").disabled = false;
    clear();
    message("");
    refresh();
}

async function start() {
    try {
        if (!window.ethers) throw new UserError("Trūksta ethers. Paleiskite npm ci ir npm run web.");
        config = await loadDeployment();
        show("address", config.address);
        window.removeEventListener("eip6963:announceProvider", announced);
        wallet ??= window.ethereum?.providers?.find(provider => provider.isMetaMask)
            ?? (window.ethereum?.isMetaMask ? window.ethereum : undefined);
        if (!wallet) throw new UserError("Naršyklėje nerasta MetaMask. Įjunkite plėtinį ir atnaujinkite puslapį.");
        api = client(wallet, config, window.ethers);
        wallet.on("accountsChanged", changed);
        wallet.on("chainChanged", changed);
        wallet.on("disconnect", changed);
        $("connect").onclick = async () => {
            try {
                await wallet.request({ method: "eth_requestAccounts" });
                changed();
            } catch (error) { message(describeError(error, api.abi), "error"); }
        };
        $("refresh").onclick = () => refresh();
        await refresh();
        setInterval(() => { if (!document.hidden) refresh(true); }, 8000);
    } catch (error) {
        clear();
        $("connect").disabled = true;
        $("refresh").onclick = () => location.reload();
        message(describeError(error, api?.abi), "error");
    }
}
window.addEventListener("DOMContentLoaded", start);
