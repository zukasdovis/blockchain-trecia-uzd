import assert from "node:assert/strict";
import { network } from "hardhat";
import { ethers } from "ethers";
import { actions, client } from "../web/tickets.js";

// Tik paskyros pasirinkimą imituojame. Užklausas ir transakcijas vykdo atskiras Hardhat tinklas.
async function deploy() {
    const chain = await network.getOrCreate();
    const [host, inspector, alice, bob] = await chain.ethers.getSigners();
    const price = ethers.parseEther("0.01");
    const tickets = await chain.ethers.deployContract("Tickets", [inspector.address, price, 3n], host);
    await tickets.waitForDeployment();
    const config = {
        chainId: 31337, address: await tickets.getAddress(), abi: JSON.parse(tickets.interface.formatJson()),
    };
    function account(person) {
        const wallet = {
            request: args => args.method === "eth_accounts"
                ? Promise.resolve([person.address]) : chain.provider.request(args),
        };
        const api = client(wallet, config, ethers);
        return {
            address: person.address,
            read: api.snapshot,
            async send(name, address = "") {
                const steps = [];
                await api.send(await api.snapshot(), name, address, phase => steps.push(phase), () => true);
                assert.deepEqual(steps, ["wallet", "submitted", "confirmed"]);
                return api.snapshot();
            },
        };
    }
    return { host: account(host), gate: account(inspector), a: account(alice), b: account(bob), price };
}

describe("Naršyklės kliento sąveika su įdiegta Tickets sutartimi", function () {
    it("perka, įleidžia tik kartą ir išmoka organizatoriui", async function () {
        const { host, gate, a, price } = await deploy();
        assert.equal((await host.send("openSales")).state, 1);
        const bought = await a.send("buyTicket");
        assert.equal(bought.ticket, 1);
        assert.equal(bought.balance, price);
        assert.deepEqual(actions(bought), []);
        await host.send("openGates");
        await gate.send("checkIn", a.address);
        await assert.rejects(gate.send("checkIn", a.address), /panaudotas/);
        assert.equal((await a.read()).ticket, 2);
        await host.send("finishEvent");
        const paid = await host.send("withdraw");
        assert.equal(paid.balance, 0n);
        assert.equal(paid.withdrawn, true);
        assert.deepEqual(actions(paid), []);
    });

    it("po atšaukimo grąžina dviem pirkėjams atskirai", async function () {
        const { host, a, b, price } = await deploy();
        await host.send("openSales");
        await a.send("buyTicket");
        await b.send("buyTicket");
        assert.equal((await host.send("cancelEvent")).balance, 2n * price);
        const first = await a.send("refund");
        assert.equal(first.ticket, 3);
        assert.equal(first.balance, price);
        assert.deepEqual(actions(first), []);
        const last = await b.send("refund");
        assert.equal(last.balance, 0n);
        assert.equal(last.sold, 2n);
        assert.deepEqual(actions(await host.read()), []);
    });
});
