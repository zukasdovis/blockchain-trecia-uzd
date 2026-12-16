import { test } from "node:test";
import assert from "node:assert/strict";
import { createRequire } from "node:module";
import { readFileSync } from "node:fs";
import { actions, client, describeError, labels, loadDeployment } from "../web/tickets.js";

const ethers = createRequire(import.meta.url)("ethers");
const organizer = ethers.getAddress("0x" + "12".repeat(20));
const inspector = ethers.getAddress("0x" + "34".repeat(20));
const visitor = ethers.getAddress("0x" + "56".repeat(20));
const config = {
    address: "0x" + "78".repeat(20), chainId: 31337,
    abi: [
        "function organizer() view returns (address)", "function inspector() view returns (address)",
        "function price() view returns (uint256)", "function capacity() view returns (uint256)",
        "function state() view returns (uint8)", "function tickets(address) view returns (uint8)",
        "function withdrawn() view returns (bool)", "function sold() view returns (uint256)",
        "function buyTicket() payable", "function checkIn(address)", "function openSales()",
        "function openGates()", "function finishEvent()", "function withdraw()", "function cancelEvent()",
        "function refund()", "error WrongState(uint8)", "error SoldOut()", "error NoValidTicket()",
    ],
};
const abi = new ethers.Interface(config.abi);
const price = ethers.parseEther("0.01");

function fakeWallet(account = visitor, state = 1) {
    const data = { organizer, inspector, price, capacity: 3n, sold: 0n, withdrawn: false, state, tickets: 0 };
    return {
        data, account, sent: [], chain: "0x7a69", code: "0x1234", status: "0x1",
        async request({ method, params }) {
            switch (method) {
                case "eth_chainId": return this.chain;
                case "eth_accounts": return this.account ? [this.account] : [];
                case "eth_getCode": return this.code;
                case "eth_getBalance": return "0x0";
                case "eth_call": {
                    const { name } = abi.parseTransaction(params[0]);
                    if (name in data) return abi.encodeFunctionResult(name, [data[name]]);
                    if (this.revert) throw { data: { data: abi.encodeErrorResult("SoldOut") } };
                    return "0x";
                }
                case "eth_sendTransaction":
                    if (this.reject) throw { code: 4001 };
                    this.sent.push(params[0]);
                    return "0x" + "ab".repeat(32);
                case "eth_getTransactionReceipt": return { status: this.status, gasUsed: "0x5208" };
                default: throw new Error(method);
            }
        },
    };
}

test("Vaidmenys ir visi 8 ABI veiksmai sutampa su sutarties sąsaja", async () => {
    const source = readFileSync(new URL("../contracts/Tickets.sol", import.meta.url), "utf8");
    const cases = [
        [organizer, 0, 0, "openSales"], [organizer, 0, 0, "cancelEvent"],
        [organizer, 1, 0, "openGates"], [organizer, 2, 0, "finishEvent"],
        [organizer, 3, 0, "withdraw"], [visitor, 1, 0, "buyTicket"],
        [visitor, 4, 1, "refund"], [inspector, 2, 1, "checkIn"],
    ];
    assert.deepEqual(cases.map(row => row[3]).sort(), Object.keys(labels).sort());
    for (const [account, state, ticket, name] of cases) {
        assert.ok(source.includes("function " + name + "("));
        const wallet = fakeWallet(account, state);
        wallet.data.tickets = ticket;
        const api = client(wallet, config, ethers);
        const view = await api.snapshot();
        const progress = [];
        await api.send(view, name, visitor, step => progress.push(step), () => true);
        assert.deepEqual(progress, ["wallet", "submitted", "confirmed"]);
        const [tx] = wallet.sent;
        assert.equal(tx.from, account);
        assert.equal(tx.to, config.address);
        assert.equal(tx.value, name === "buyTicket" ? ethers.toQuantity(price) : undefined);
        assert.equal(abi.parseTransaction(tx).name, name);
        if (name === "checkIn") assert.equal(abi.parseTransaction(tx).args[0], visitor);
    }
});

test("Svečias, išparduota, antras pirkimas, grąžinimas ir išmokėjimas", () => {
    const v = { role: "Lankytojas", ticket: 0, state: 1, capacity: 3n, sold: 1n };
    for (const delta of [{ role: "Svečias" }, { ticket: 1 }, { sold: 3n }, { state: 4, ticket: 3 },
        { role: "Organizatorius", state: 3, withdrawn: true }, { role: "Kontrolierius" }]) {
        assert.deepEqual(actions({ ...v, ...delta }), []);
    }
});

test("Netinkamas tinklas arba tuščias sutarties adresas", async () => {
    const wallet = fakeWallet();
    const api = client(wallet, config, ethers);
    wallet.chain = "0x1";
    await assert.rejects(api.snapshot(), /31337/);
    wallet.chain = "0x7a69";
    wallet.code = "0x";
    await assert.rejects(api.snapshot(), /sutarties nėra/);
    assert.throws(() => client(wallet, { ...config, chainId: 1 }, ethers), /vietinės/);
});

test("Pasikeitusi paskyra arba tinklas neleidžia pateikti seno veiksmo", async () => {
    const wallet = fakeWallet();
    const api = client(wallet, config, ethers);
    const v = await api.snapshot();
    wallet.account = organizer;
    await assert.rejects(api.send(v, "buyTicket", "", null, () => true), /Paskyra/);
    assert.equal((await api.snapshot()).role, "Organizatorius");
    wallet.chain = "0x1";
    await assert.rejects(api.send(v, "buyTicket", "", null, () => true), /31337/);
    assert.equal(wallet.sent.length, 0);
});

test("Neteisingas adresas ir pakartotinis skenavimas", async () => {
    const wallet = fakeWallet(inspector, 2);
    const api = client(wallet, config, ethers);
    const v = await api.snapshot();
    wallet.data.tickets = 2;
    await assert.rejects(api.send(v, "checkIn", "xxx"), /adresą/);
    await assert.rejects(api.send(v, "checkIn", visitor), /panaudotas/);
    assert.equal(wallet.sent.length, 0);
});

test("Piniginės atmetimas ir Solidity klaida atskiriami", async () => {
    const wallet = fakeWallet();
    const api = client(wallet, config, ethers);
    const send = async () => api.send(await api.snapshot(), "buyTicket", "", () => {}, () => true);
    wallet.reject = true;
    await assert.rejects(send(), e => describeError(e, api.abi).includes("piniginėje"));
    wallet.revert = true;
    await assert.rejects(send(), e => describeError(e, api.abi).includes("parduoti"));
    assert.equal(wallet.sent.length, 0);
});

test("Nesėkmingas kvitas nerodomas kaip patvirtinimas", async () => {
    const wallet = fakeWallet();
    wallet.status = "0x0";
    const api = client(wallet, config, ethers);
    const progress = [];
    await assert.rejects(api.send(await api.snapshot(), "buyTicket", "", step => progress.push(step),
        () => true), /atmetė/);
    assert.deepEqual(progress, ["wallet", "submitted"]);
});

async function mount(t) {
    // Tik būsenų patikra. Maketo ir MetaMask iššokančio lango čia nėra.
    const html = readFileSync(new URL("../web/index.html", import.meta.url), "utf8");
    const element = () => ({
        style: {}, dataset: {}, children: [], value: "",
        append(child) { this.children.push(child); },
        replaceChildren() { this.children = []; },
        setAttribute() {}, removeAttribute() {},
    });
    const nodes = Object.fromEntries([...html.matchAll(/id="([^"]+)"/g)].map(m => [m[1], element()]));
    const handlers = {};
    const wallet = fakeWallet(null);
    const request = wallet.request.bind(wallet);
    wallet.request = async args => {
        if (args.method === "eth_requestAccounts") {
            wallet.account = visitor;
            return [visitor];
        }
        if (args.method === "eth_getTransactionReceipt") {
            wallet.data.sold = 1n;
            wallet.data.tickets = 1;
        }
        return request(args);
    };
    wallet.on = (name, fn) => { handlers[name] = fn; };
    globalThis.document = {
        createElement: element, createElementNS: element,
        getElementById: name => { assert.ok(nodes[name], name); return nodes[name]; },
    };
    globalThis.window = {
        ethers, ethereum: { isMetaMask: true },
        addEventListener(name, fn) { handlers[name] = fn; },
        removeEventListener(name) { delete handlers[name]; },
        dispatchEvent() {
            handlers["eip6963:announceProvider"]({ detail: { info: { rdns: "io.metamask" }, provider: wallet } });
        },
    };
    t.mock.method(globalThis, "fetch", async () => ({ ok: true, json: async () => config }));
    t.mock.method(globalThis, "setInterval", () => 0);
    t.after(() => { delete globalThis.window; delete globalThis.document; });
    const settle = () => new Promise(resolve => setImmediate(resolve));
    await import("../web/app.js?" + encodeURIComponent(t.name));
    await handlers.DOMContentLoaded();
    return { nodes, wallet, handlers, settle };
}

test("Kontrolierius gali taisyti adresą po klaidos, bet jo nemato kita paskyra", async t => {
    const { nodes, wallet, handlers, settle } = await mount(t);
    wallet.account = inspector;
    wallet.data.state = 2;
    handlers.accountsChanged();
    await settle();
    nodes.visitor.value = visitor;
    await nodes.actions.children[0].onclick();
    assert.match(nodes.message.textContent, /neturi galiojančio/);
    assert.equal(wallet.sent.length, 0);
    assert.equal(nodes.visitor.value, visitor);
    wallet.data.tickets = 1;
    await nodes.actions.children[0].onclick();
    assert.equal(wallet.sent.length, 1);
    assert.equal(nodes.visitor.value, "");
    nodes.visitor.value = visitor;
    wallet.account = organizer;
    handlers.accountsChanged();
    await settle();
    assert.equal(nodes.visitor.value, "");
});

test("Sąsaja atnaujina veiksmus pakeitus paskyrą, tinklą ir gavus kvitą", async t => {
    const { nodes, wallet, handlers, settle } = await mount(t);
    assert.equal(nodes.role.textContent, "Svečias");
    await nodes.connect.onclick();
    await settle();
    assert.equal(nodes.role.textContent, "Lankytojas");
    assert.equal(nodes.actions.children.length, 1);
    await nodes.actions.children[0].onclick();
    assert.match(nodes.message.textContent, /Patvirtinta/);
    assert.equal(nodes.sold.textContent, "1 / 3");
    assert.equal(nodes.actions.children.length, 0);
    wallet.account = organizer;
    handlers.accountsChanged();
    await settle();
    assert.equal(nodes.role.textContent, "Organizatorius");
    assert.equal(nodes.actions.children.length, 2);
    wallet.chain = "0x1";
    handlers.chainChanged();
    await settle();
    assert.match(nodes.message.textContent, /31337/);
    assert.equal(nodes.actions.children.length, 0);
    assert.equal(nodes.account.textContent, "—");
});

test("Diegimas su bendru failu arba C++ su dviem failais", async () => {
    const { abi, ...address } = config;
    const files = { "./contract.json": config };
    const calls = [];
    async function read(path, options) {
        calls.push(path);
        assert.equal(options.cache, "no-store");
        return { ok: path in files, json: async () => structuredClone(files[path]) };
    }
    assert.deepEqual(await loadDeployment(read), config);
    assert.deepEqual(calls, ["./contract.json"]);
    files["./contract.json"] = address;
    await assert.rejects(loadDeployment(read), /Tickets.json/);
    files["./Tickets.json"] = { abi: [] };
    await assert.rejects(loadDeployment(read), /ABI/);
    files["./Tickets.json"] = { abi, bytecode: "0x1234" };
    assert.deepEqual(await loadDeployment(read), config);
    delete files["./contract.json"];
    await assert.rejects(loadDeployment(read), /contract.json/);
});
