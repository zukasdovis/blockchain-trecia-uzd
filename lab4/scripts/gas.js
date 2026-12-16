import { network } from "hardhat";
import { execFileSync } from "node:child_process";
import { writeFile } from "node:fs/promises";
import assert from "node:assert/strict";

const { ethers } = await network.getOrCreate();
const { chainId } = await ethers.provider.getNetwork();
assert.equal(chainId, 31337n);
const [host, inspector, visitor] = await ethers.getSigners();
const price = ethers.parseEther("0.01");
const t = await ethers.deployContract("Tickets", [inspector.address, price, 3n], host);
await t.waitForDeployment();
const address = await t.getAddress();
const revision = execFileSync("git", ["rev-parse", "--short", "HEAD"], { encoding: "utf8" }).trim();
const rows = [];
async function measure(name, changes, tx) {
    const receipt = await (await tx).wait();
    assert.equal(receipt.status, 1);
    rows.push("| " + [name, changes, receipt.gasUsed, receipt.hash].join(" | ") + " |");
    return receipt;
}

const data = t.interface.encodeFunctionData("price");
const before = await ethers.provider.getBlockNumber();
const raw = await ethers.provider.send("eth_call", [{ to: address, data }, "latest"]);
assert.equal(t.interface.decodeFunctionResult("price", raw)[0], price);
assert.equal(await ethers.provider.getBlockNumber(), before);
await measure("openSales()", "Created → Sales", t.openSales());
const purchase = await measure("buyTicket()", "Naujas bilietas, sold + 1, ETH į sutartį",
    t.connect(visitor).buyTicket({ value: price }));
await measure("openGates()", "Sales → Entry", t.openGates());
await measure("checkIn()", "Valid → Used", t.connect(inspector).checkIn(visitor.address));
await measure("finishEvent()", "Entry → Finished", t.finishEvent());
await measure("withdraw()", "withdrawn = true, ETH organizatoriui", t.withdraw());
assert.equal(await ethers.provider.getBalance(address), 0n);
const report = [
    "# Vietinis gas bandymas", "",
    "Hardhat " + chainId + ", Git " + revision + ", " + new Date().toISOString() + ".",
    "Nauja sutartis, 3 vietos, vienas pirkėjas, vienas panaudotas bilietas. Komanda `npm run gas`.", "",
    "| Funkcija | Pakeitimas | gasUsed | Transakcija |", "|---|---|---:|---|", ...rows, "",
    "Pirkimo mokestis yra " + purchase.gasUsed + " × " + purchase.gasPrice + " = " +
        (purchase.gasUsed * purchase.gasPrice) + " wei. Bilietui papildomai pervesta " + price + " wei.", "",
    "Pirmas pirkimas įrašo bilietą ir padidina parduotų bilietų skaitiklį nuo nulio. " +
        "Įleidimas pakeičia jau įrašytą bilieto būseną. Pajamų išmokėjimas papildomai atlieka ETH pervedimą. " +
        "Šie skirtingi atminties įrašai ir išoriniai kvietimai turi skirtingas gas sąnaudas.", "",
    "price() per eth_call grąžino " + price + " wei. Bloko aukštis liko " + before +
        ". Mazgas vietoje įvykdė skaitymą, transakcija nepateikta ir naudotojui tinklo mokesčio nėra.", "",
].join("\n");
console.log(report);
await writeFile("docs/gas-latest.md", report);
