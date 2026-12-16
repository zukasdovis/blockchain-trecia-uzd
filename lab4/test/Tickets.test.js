import { expect } from "chai";
import { network } from "hardhat";

const { ethers } = await network.getOrCreate();

const PRICE = ethers.parseEther("0.01");
const CAPACITY = 2n;
const State = { Created: 0n, Sales: 1n, Entry: 2n, Finished: 3n, Cancelled: 4n };
const Ticket = { None: 0n, Valid: 1n, Used: 2n, Refunded: 3n };

async function deployTickets(capacity = CAPACITY) {
    const [organizer, inspector, alice, bob, carol] = await ethers.getSigners();
    const tickets = await ethers.deployContract("Tickets", [inspector.address, PRICE, capacity], organizer);
    return { tickets, organizer, inspector, alice, bob, carol };
}

async function snapshot(tickets) {
    const address = await tickets.getAddress();
    return {
        state: await tickets.state(),
        sold: await tickets.sold(),
        withdrawn: await tickets.withdrawn(),
        balance: await ethers.provider.getBalance(address),
    };
}

describe("Tickets", function () {
    describe("diegimas", function () {
        it("išsaugo organizatorių, kontrolierių, kainą ir talpą", async function () {
            const { tickets, organizer, inspector } = await deployTickets();
            expect(await tickets.organizer()).to.equal(organizer.address);
            expect(await tickets.inspector()).to.equal(inspector.address);
            expect(await tickets.price()).to.equal(PRICE);
            expect(await tickets.capacity()).to.equal(CAPACITY);
            expect(await tickets.state()).to.equal(State.Created);
        });

        it("atmeta nulinį ar paties organizatoriaus kontrolierių, nulinę kainą ir talpą", async function () {
            const [organizer, inspector] = await ethers.getSigners();
            const factory = await ethers.getContractFactory("Tickets", organizer);
            await expect(factory.deploy(ethers.ZeroAddress, PRICE, 1n)).to.be.revertedWithCustomError(factory, "InvalidInspector");
            await expect(factory.deploy(organizer.address, PRICE, 1n)).to.be.revertedWithCustomError(factory, "InvalidInspector");
            await expect(factory.deploy(inspector.address, 0n, 1n)).to.be.revertedWithCustomError(factory, "InvalidPrice");
            await expect(factory.deploy(inspector.address, PRICE, 0n)).to.be.revertedWithCustomError(factory, "InvalidCapacity");
        });
    });

    describe("sėkminga eiga nuo diegimo iki pajamų", function () {
        it("parduoda, įleidžia ir išmoka pajamas vieną kartą", async function () {
            const { tickets, organizer, inspector, alice, bob } = await deployTickets();

            await expect(tickets.connect(organizer).openSales()).to.emit(tickets, "SalesOpened");
            await expect(tickets.connect(alice).buyTicket({ value: PRICE }))
                .to.emit(tickets, "TicketBought").withArgs(alice.address, PRICE);
            await tickets.connect(bob).buyTicket({ value: PRICE });
            expect(await tickets.sold()).to.equal(2n);
            expect(await ethers.provider.getBalance(await tickets.getAddress())).to.equal(2n * PRICE);

            await expect(tickets.connect(organizer).openGates()).to.emit(tickets, "GatesOpened").withArgs(2n);
            await expect(tickets.connect(inspector).checkIn(alice.address))
                .to.emit(tickets, "CheckedIn").withArgs(alice.address);
            expect(await tickets.tickets(alice.address)).to.equal(Ticket.Used);
            expect(await tickets.tickets(bob.address)).to.equal(Ticket.Valid);

            await expect(tickets.connect(organizer).finishEvent()).to.emit(tickets, "EventFinished");
            const withdrawTx = tickets.connect(organizer).withdraw();
            await expect(withdrawTx).to.changeEtherBalances(ethers, [organizer, tickets], [2n * PRICE, -2n * PRICE]);
            await expect(withdrawTx).to.emit(tickets, "Withdrawn").withArgs(organizer.address, 2n * PRICE);
            expect(await tickets.withdrawn()).to.equal(true);
            expect(await tickets.state()).to.equal(State.Finished);

            await expect(tickets.connect(organizer).withdraw()).to.be.revertedWithCustomError(tickets, "AlreadyWithdrawn");
        });
    });

    describe("neleistini veiksmai nekeičia būsenos ir apskaitos", function () {
        it("svetima paskyra negali valdyti renginio, žymėti bilietų ar atsiimti pajamų", async function () {
            const { tickets, organizer, inspector, alice, bob } = await deployTickets();
            await expect(tickets.connect(alice).openSales()).to.be.revertedWithCustomError(tickets, "NotOrganizer");
            await expect(tickets.connect(inspector).openSales()).to.be.revertedWithCustomError(tickets, "NotOrganizer");

            await tickets.connect(organizer).openSales();
            await tickets.connect(alice).buyTicket({ value: PRICE });
            await tickets.connect(organizer).openGates();

            const before = await snapshot(tickets);
            await expect(tickets.connect(bob).checkIn(alice.address)).to.be.revertedWithCustomError(tickets, "NotInspector");
            await expect(tickets.connect(organizer).checkIn(alice.address)).to.be.revertedWithCustomError(tickets, "NotInspector");
            await expect(tickets.connect(alice).finishEvent()).to.be.revertedWithCustomError(tickets, "NotOrganizer");
            expect(await snapshot(tickets)).to.deep.equal(before);
            expect(await tickets.tickets(alice.address)).to.equal(Ticket.Valid);

            await tickets.connect(organizer).finishEvent();
            await expect(tickets.connect(bob).withdraw()).to.be.revertedWithCustomError(tickets, "NotOrganizer");
            expect(await tickets.withdrawn()).to.equal(false);
        });

        it("pirkimas tik prekybos metu, už tikslią kainą, kol yra vietų, vienas adresui", async function () {
            const { tickets, organizer, alice, bob, carol } = await deployTickets();
            await expect(tickets.connect(alice).buyTicket({ value: PRICE }))
                .to.be.revertedWithCustomError(tickets, "WrongState").withArgs(State.Created);

            await tickets.connect(organizer).openSales();
            await expect(tickets.connect(alice).buyTicket({ value: PRICE - 1n }))
                .to.be.revertedWithCustomError(tickets, "WrongPayment").withArgs(PRICE, PRICE - 1n);
            await expect(tickets.connect(alice).buyTicket({ value: PRICE + 1n }))
                .to.be.revertedWithCustomError(tickets, "WrongPayment");

            await tickets.connect(alice).buyTicket({ value: PRICE });
            const before = await snapshot(tickets);
            await expect(tickets.connect(alice).buyTicket({ value: PRICE }))
                .to.be.revertedWithCustomError(tickets, "AlreadyHasTicket");
            expect(await snapshot(tickets)).to.deep.equal(before);

            await tickets.connect(bob).buyTicket({ value: PRICE });
            await expect(tickets.connect(carol).buyTicket({ value: PRICE })).to.be.revertedWithCustomError(tickets, "SoldOut");
            expect(await tickets.sold()).to.equal(CAPACITY);
        });

        it("organizatorius ir kontrolierius bilietų pirkti negali", async function () {
            const { tickets, organizer, inspector } = await deployTickets();
            await tickets.connect(organizer).openSales();
            await expect(tickets.connect(organizer).buyTicket({ value: PRICE }))
                .to.be.revertedWithCustomError(tickets, "StaffCannotBuy");
            await expect(tickets.connect(inspector).buyTicket({ value: PRICE }))
                .to.be.revertedWithCustomError(tickets, "StaffCannotBuy");
            expect(await tickets.sold()).to.equal(0n);
        });

        it("tas pats bilietas neįleidžiamas du kartus, be bilieto neįleidžiama", async function () {
            const { tickets, organizer, inspector, alice, bob } = await deployTickets();
            await tickets.connect(organizer).openSales();
            await tickets.connect(alice).buyTicket({ value: PRICE });
            await expect(tickets.connect(inspector).checkIn(alice.address))
                .to.be.revertedWithCustomError(tickets, "WrongState").withArgs(State.Sales);

            await tickets.connect(organizer).openGates();
            await expect(tickets.connect(bob).buyTicket({ value: PRICE }))
                .to.be.revertedWithCustomError(tickets, "WrongState").withArgs(State.Entry);
            await tickets.connect(inspector).checkIn(alice.address);
            await expect(tickets.connect(inspector).checkIn(alice.address)).to.be.revertedWithCustomError(tickets, "NoValidTicket");
            await expect(tickets.connect(inspector).checkIn(bob.address)).to.be.revertedWithCustomError(tickets, "NoValidTicket");
        });
    });

    describe("atšaukimas ir grąžinimas", function () {
        it("grąžina kiekvienam savininkui jo kainą vieną kartą, sold nemažėja", async function () {
            const { tickets, organizer, alice, bob, carol } = await deployTickets();
            await tickets.connect(organizer).openSales();
            await tickets.connect(alice).buyTicket({ value: PRICE });
            await tickets.connect(bob).buyTicket({ value: PRICE });

            await expect(tickets.connect(alice).cancelEvent()).to.be.revertedWithCustomError(tickets, "NotOrganizer");
            await expect(tickets.connect(alice).refund())
                .to.be.revertedWithCustomError(tickets, "WrongState").withArgs(State.Sales);

            await expect(tickets.connect(organizer).cancelEvent()).to.emit(tickets, "EventCancelled");
            const refundTx = tickets.connect(alice).refund();
            await expect(refundTx).to.changeEtherBalances(ethers, [alice, tickets], [PRICE, -PRICE]);
            await expect(refundTx).to.emit(tickets, "Refunded").withArgs(alice.address, PRICE);
            expect(await tickets.tickets(alice.address)).to.equal(Ticket.Refunded);

            const before = await snapshot(tickets);
            await expect(tickets.connect(alice).refund()).to.be.revertedWithCustomError(tickets, "NoValidTicket");
            await expect(tickets.connect(carol).refund()).to.be.revertedWithCustomError(tickets, "NoValidTicket");
            expect(await snapshot(tickets)).to.deep.equal(before);

            await tickets.connect(bob).refund();
            expect(await ethers.provider.getBalance(await tickets.getAddress())).to.equal(0n);
            expect(await tickets.sold()).to.equal(2n);
        });

        it("po atšaukimo negalima nei pirkti, nei įleisti, nei atsiimti pajamų", async function () {
            const { tickets, organizer } = await deployTickets();
            await tickets.connect(organizer).cancelEvent();
            expect(await tickets.state()).to.equal(State.Cancelled);
            await expect(tickets.connect(organizer).openSales()).to.be.revertedWithCustomError(tickets, "WrongState");
            await expect(tickets.connect(organizer).openGates()).to.be.revertedWithCustomError(tickets, "WrongState");
            await expect(tickets.connect(organizer).withdraw()).to.be.revertedWithCustomError(tickets, "WrongState");
            await expect(tickets.connect(organizer).cancelEvent()).to.be.revertedWithCustomError(tickets, "WrongState");
        });

        it("atidarius vartus atšaukti nebegalima, todėl grąžinimas ir pajamos nesusikerta", async function () {
            const { tickets, organizer, alice } = await deployTickets();
            await tickets.connect(organizer).openSales();
            await tickets.connect(alice).buyTicket({ value: PRICE });
            await tickets.connect(organizer).openGates();
            await expect(tickets.connect(organizer).cancelEvent())
                .to.be.revertedWithCustomError(tickets, "WrongState").withArgs(State.Entry);
            await tickets.connect(organizer).finishEvent();
            await expect(tickets.connect(alice).refund())
                .to.be.revertedWithCustomError(tickets, "WrongState").withArgs(State.Finished);
        });
    });
});
