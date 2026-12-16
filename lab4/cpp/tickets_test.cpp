// Automated tests for Tickets against the local Hardhat node. Each test deploys a fresh contract.
// Run from the lab4 folder after `npx hardhat build`, with `npx hardhat node` running.
#include <functional>
#include <iostream>
#include "tickets.hpp"

using eth::u128;
using tickets::Contract;

static const u128 PRICE = 10'000'000'000'000'000;  // 0.01 ETH
static std::vector<std::string> acc;               // #0 organizer, #1 inspector, #2-#5 visitors
#define ORG acc[0]
#define INS acc[1]

struct Failure : std::runtime_error {
    using std::runtime_error::runtime_error;
};

static void check(bool ok, const std::string& what) {
    if (!ok) throw Failure(what);
}

// The call must revert with custom error `error_sig` (e.g. "NotOrganizer()") and leave the state untouched.
static void expect_revert(const Contract& c, const std::function<void()>& action, const std::string& error_sig) {
    int state = c.state();
    u128 sold = c.sold(), held = eth::balance(c.address);
    try {
        action();
    } catch (const eth::RpcError& e) {
        std::string msg = e.what(), name = error_sig.substr(0, error_sig.find('('));
        check(msg.find(name) != std::string::npos || msg.find(eth::selector(error_sig)) != std::string::npos,
              "expected " + error_sig + ", node said: " + msg.substr(0, 200));
        check(c.state() == state && c.sold() == sold && eth::balance(c.address) == held, error_sig + " changed the contract state");
        return;
    }
    throw Failure("expected revert " + error_sig + " but the transaction succeeded");
}

static bool has_event(const std::string& receipt, const std::string& event_sig) {
    return receipt.find(eth::topic(event_sig)) != std::string::npos;
}

static Contract fresh(u128 capacity = 3) { return Contract{tickets::deploy(ORG, INS, PRICE, capacity).first}; }

static Contract on_sale(u128 capacity = 3) {
    Contract c = fresh(capacity);
    c.send(ORG, "openSales()");
    return c;
}

static const std::vector<std::pair<std::string, std::function<void()>>> TESTS = {
    {"keccak256 and selectors match known Ethereum values", [] {
         check(eth::to_hex(eth::keccak256("")) == "c5d2460186f7233c927e7db2dcc703c0e500b653ca82273b7bfad8045d85a470", "keccak256(\"\")");
         check(eth::selector("transfer(address,uint256)") == "a9059cbb", "transfer selector");
     }},

    {"deployment stores roles, price, capacity and starts in Created", [] {
         Contract c = fresh();
         check(c.read_address("organizer()") == ORG && c.read_address("inspector()") == INS, "roles");
         check(c.read("price()") == PRICE && c.read("capacity()") == 3, "price/capacity");
         check(c.state() == tickets::Created && c.sold() == 0 && c.read("withdrawn()") == 0, "initial state");
     }},

    {"deployment rejects invalid inspector, zero price and zero capacity", [] {
         auto deploy_fails = [](const std::string& inspector, u128 price, u128 capacity, const std::string& error) {
             try {
                 tickets::deploy(ORG, inspector, price, capacity);
             } catch (const eth::RpcError& e) {
                 check(std::string(e.what()).find(error) != std::string::npos, "expected " + error + ", got " + e.what());
                 return;
             }
             throw Failure("deployment should fail with " + error);
         };
         deploy_fails("0x0000000000000000000000000000000000000000", PRICE, 3, "InvalidInspector");
         deploy_fails(ORG, PRICE, 3, "InvalidInspector");
         deploy_fails(INS, 0, 3, "InvalidPrice");
         deploy_fails(INS, PRICE, 0, "InvalidCapacity");
     }},

    {"happy path: sell, enter, check in, finish, organizer withdraws sold * price", [] {
         Contract c = fresh();
         check(has_event(c.send(ORG, "openSales()"), "SalesOpened()"), "SalesOpened event");
         u128 before = eth::balance(acc[2]);
         std::string r = c.send(acc[2], "buyTicket()", "", PRICE);
         check(has_event(r, "TicketBought(address,uint256)"), "TicketBought event");
         check(eth::balance(acc[2]) == before - PRICE - eth::fee(r), "visitor paid exactly the price plus gas");
         c.send(acc[3], "buyTicket()", "", PRICE);
         check(c.sold() == 2 && eth::balance(c.address) == 2 * PRICE && c.ticket(acc[2]) == tickets::Valid, "after sales");
         check(has_event(c.send(ORG, "openGates()"), "GatesOpened(uint256)"), "GatesOpened event");
         check(has_event(c.send(INS, "checkIn(address)", eth::addr_word(acc[2])), "CheckedIn(address)"), "CheckedIn event");
         check(c.ticket(acc[2]) == tickets::Used && c.ticket(acc[3]) == tickets::Valid, "ticket states after check-in");
         check(has_event(c.send(ORG, "finishEvent()"), "EventFinished()"), "EventFinished event");
         u128 org_before = eth::balance(ORG);
         r = c.send(ORG, "withdraw()");
         check(has_event(r, "Withdrawn(address,uint256)"), "Withdrawn event");
         check(eth::balance(ORG) == org_before + 2 * PRICE - eth::fee(r), "organizer received sold * price");
         check(eth::balance(c.address) == 0 && c.read("withdrawn()") == 1 && c.state() == tickets::Finished, "final state");
     }},

    {"only the organizer can manage the event, only the inspector can check in", [] {
         Contract c = fresh();
         expect_revert(c, [&] { c.send(acc[2], "openSales()"); }, "NotOrganizer()");
         expect_revert(c, [&] { c.send(INS, "openSales()"); }, "NotOrganizer()");
         c.send(ORG, "openSales()");
         c.send(acc[2], "buyTicket()", "", PRICE);
         expect_revert(c, [&] { c.send(acc[2], "cancelEvent()"); }, "NotOrganizer()");
         expect_revert(c, [&] { c.send(acc[2], "openGates()"); }, "NotOrganizer()");
         c.send(ORG, "openGates()");
         expect_revert(c, [&] { c.send(ORG, "checkIn(address)", eth::addr_word(acc[2])); }, "NotInspector()");
         expect_revert(c, [&] { c.send(acc[2], "checkIn(address)", eth::addr_word(acc[2])); }, "NotInspector()");
         expect_revert(c, [&] { c.send(INS, "finishEvent()"); }, "NotOrganizer()");
         c.send(ORG, "finishEvent()");
         expect_revert(c, [&] { c.send(acc[2], "withdraw()"); }, "NotOrganizer()");
     }},

    {"actions in the wrong state are rejected", [] {
         Contract c = fresh();
         expect_revert(c, [&] { c.send(acc[2], "buyTicket()", "", PRICE); }, "WrongState(uint8)");
         expect_revert(c, [&] { c.send(ORG, "openGates()"); }, "WrongState(uint8)");
         c.send(ORG, "openSales()");
         expect_revert(c, [&] { c.send(ORG, "openSales()"); }, "WrongState(uint8)");
         expect_revert(c, [&] { c.send(INS, "checkIn(address)", eth::addr_word(acc[2])); }, "WrongState(uint8)");
         expect_revert(c, [&] { c.send(ORG, "withdraw()"); }, "WrongState(uint8)");
         expect_revert(c, [&] { c.send(acc[2], "refund()"); }, "WrongState(uint8)");
         c.send(ORG, "openGates()");
         expect_revert(c, [&] { c.send(acc[2], "buyTicket()", "", PRICE); }, "WrongState(uint8)");
         expect_revert(c, [&] { c.send(ORG, "cancelEvent()"); }, "WrongState(uint8)");
     }},

    {"buying checks payment, staff, capacity and one ticket per address", [] {
         Contract c = on_sale(2);
         expect_revert(c, [&] { c.send(acc[2], "buyTicket()", "", PRICE - 1); }, "WrongPayment(uint256,uint256)");
         expect_revert(c, [&] { c.send(acc[2], "buyTicket()", "", PRICE + 1); }, "WrongPayment(uint256,uint256)");
         expect_revert(c, [&] { c.send(ORG, "buyTicket()", "", PRICE); }, "StaffCannotBuy()");
         expect_revert(c, [&] { c.send(INS, "buyTicket()", "", PRICE); }, "StaffCannotBuy()");
         c.send(acc[2], "buyTicket()", "", PRICE);
         expect_revert(c, [&] { c.send(acc[2], "buyTicket()", "", PRICE); }, "AlreadyHasTicket()");
         c.send(acc[3], "buyTicket()", "", PRICE);
         expect_revert(c, [&] { c.send(acc[4], "buyTicket()", "", PRICE); }, "SoldOut()");
         check(c.sold() == 2 && eth::balance(c.address) == 2 * PRICE, "only the two valid purchases were counted");
     }},

    {"a ticket is checked in once and only if it was bought", [] {
         Contract c = on_sale();
         c.send(acc[2], "buyTicket()", "", PRICE);
         c.send(ORG, "openGates()");
         c.send(INS, "checkIn(address)", eth::addr_word(acc[2]));
         expect_revert(c, [&] { c.send(INS, "checkIn(address)", eth::addr_word(acc[2])); }, "NoValidTicket()");
         expect_revert(c, [&] { c.send(INS, "checkIn(address)", eth::addr_word(acc[3])); }, "NoValidTicket()");
     }},

    {"cancellation refunds each holder exactly once", [] {
         Contract c = on_sale();
         c.send(acc[2], "buyTicket()", "", PRICE);
         c.send(acc[3], "buyTicket()", "", PRICE);
         check(has_event(c.send(ORG, "cancelEvent()"), "EventCancelled()"), "EventCancelled event");
         u128 before = eth::balance(acc[2]);
         std::string r = c.send(acc[2], "refund()");
         check(has_event(r, "Refunded(address,uint256)"), "Refunded event");
         check(eth::balance(acc[2]) == before + PRICE - eth::fee(r), "visitor got the price back");
         check(c.ticket(acc[2]) == tickets::Refunded && eth::balance(c.address) == PRICE, "after first refund");
         expect_revert(c, [&] { c.send(acc[2], "refund()"); }, "NoValidTicket()");
         expect_revert(c, [&] { c.send(acc[4], "refund()"); }, "NoValidTicket()");
         expect_revert(c, [&] { c.send(acc[2], "buyTicket()", "", PRICE); }, "WrongState(uint8)");
         expect_revert(c, [&] { c.send(ORG, "withdraw()"); }, "WrongState(uint8)");
         c.send(acc[3], "refund()");
         check(eth::balance(c.address) == 0, "all money returned");
     }},

    {"the organizer cannot withdraw twice", [] {
         Contract c = on_sale();
         c.send(acc[2], "buyTicket()", "", PRICE);
         c.send(ORG, "openGates()");
         c.send(ORG, "finishEvent()");
         c.send(ORG, "withdraw()");
         expect_revert(c, [&] { c.send(ORG, "withdraw()"); }, "AlreadyWithdrawn()");
     }},
};

int main() {
    try {
        acc = eth::accounts();
        if (acc.size() < 6) throw std::runtime_error("the node must expose at least 6 unlocked accounts");
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
    int failed = 0;
    for (const auto& [name, test] : TESTS) {
        try {
            test();
            std::cout << "  ok    " << name << "\n";
        } catch (const std::exception& e) {
            failed++;
            std::cout << "  FAIL  " << name << "\n        " << e.what() << "\n";
        }
    }
    std::cout << "\n" << TESTS.size() - failed << " passing, " << failed << " failing\n";
    return failed ? 1 : 0;
}
