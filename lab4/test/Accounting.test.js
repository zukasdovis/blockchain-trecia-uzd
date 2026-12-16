import { expect } from "chai";
import { network } from "hardhat";

const { ethers } = await network.getOrCreate();
const price = ethers.parseEther("0.01");

async function setup() {
    const [host, inspector, a, b, c, outsider] = await ethers.getSigners();
    const tickets = await ethers.deployContract("Tickets", [inspector.address, price, 3n], host);
    await tickets.waitForDeployment();
    const address = await tickets.getAddress();
    const accounts = [host, inspector, a, b, c, outsider];
    const balance = () => ethers.provider.getBalance(address);
    const buy = visitor => tickets.connect(visitor).buyTicket({ value: price });

    async function snapshot() {
        return Promise.all([tickets.state(), tickets.sold(), tickets.withdrawn(), balance(),
            ...accounts.map(person => tickets.tickets(person.address))]);
    }

    async function rejected(action, reason) {
        const before = await snapshot();
        await expect(action()).to.be.revertedWithCustomError(tickets, reason);
        expect(await snapshot()).to.deep.equal(before);
    }

    return { tickets, inspector, a, b, c, outsider, buy, balance, rejected };
}

describe("Trijų vietų renginio apskaita", function () {
    it("tikrina išteklius po kiekvieno atmesto pirkimo ir įėjimo", async function () {
        const { tickets, inspector, a, b, c, outsider, buy, balance, rejected } = await setup();
        await rejected(() => buy(a), "WrongState");
        await tickets.openSales();
        for (const value of [0n, price - 1n, price + 1n]) {
            await rejected(() => tickets.connect(a).buyTicket({ value }), "WrongPayment");
        }
        await buy(a);
        await rejected(() => buy(a), "AlreadyHasTicket");
        await buy(b);
        await buy(c);
        await rejected(() => buy(outsider), "SoldOut");
        await tickets.openGates();
        await rejected(() => tickets.connect(a).checkIn(b.address), "NotInspector");
        await tickets.connect(inspector).checkIn(a.address);
        await rejected(() => tickets.connect(inspector).checkIn(a.address), "NoValidTicket");
        await rejected(() => tickets.connect(inspector).checkIn(outsider.address), "NoValidTicket");
        await rejected(() => tickets.cancelEvent(), "WrongState");
        expect(await balance()).to.equal(3n * price);
    });

    it("grąžina atvirkštine tvarka ir saugo kitų lankytojų lėšas", async function () {
        const { tickets, a, b, c, outsider, buy, balance, rejected } = await setup();
        await tickets.openSales();
        for (const person of [a, b, c]) await buy(person);
        await tickets.cancelEvent();
        await rejected(() => tickets.connect(outsider).refund(), "NoValidTicket");
        for (const [index, person] of [c, b, a].entries()) {
            const tx = await tickets.connect(person).refund();
            await expect(tx).to.changeEtherBalances(ethers, [person, tickets], [price, -price]);
            expect(await balance()).to.equal(BigInt(2 - index) * price);
            expect(await tickets.sold()).to.equal(3n);
            expect(await tickets.tickets(person.address)).to.equal(3n);
            await rejected(() => tickets.connect(person).refund(), "NoValidTicket");
            await rejected(() => tickets.withdraw(), "WrongState");
        }
    });

    it("nepanaudotas bilietas neleidžia įeiti ar atgauti pinigų pasibaigus renginiui", async function () {
        const { tickets, inspector, a, b, buy, balance, rejected } = await setup();
        await tickets.openSales();
        await buy(a);
        await buy(b);
        await tickets.openGates();
        await tickets.connect(inspector).checkIn(a.address);
        await rejected(() => tickets.withdraw(), "WrongState");
        await tickets.finishEvent();
        expect(await tickets.tickets(b.address)).to.equal(1n);
        await rejected(() => tickets.connect(inspector).checkIn(b.address), "WrongState");
        await rejected(() => tickets.connect(b).refund(), "WrongState");
        await rejected(() => tickets.connect(b).withdraw(), "NotOrganizer");
        await tickets.withdraw();
        expect(await balance()).to.equal(0n);
        await rejected(() => tickets.withdraw(), "AlreadyWithdrawn");
    });
});
