// Automated tests for the Tickets contract. Every test deploys its own fresh contract.
// Run it from the lab4 folder, after `npx hardhat build`, while `npx hardhat node` is running.
#include <iostream>
#include "tickets.hpp"

using namespace std;

const uint64_t PRICE = 10000000000000000;  // 0.01 ETH in wei
const uint64_t TEN_ETH = 10000000000000000000ULL;

// Test accounts from the node: #0 organizer, #1 inspector, #2-#4 visitors.
string organizer, inspector, alice, bob, carol;

// Address of the contract the current test uses.
string contract;

// ---------- helpers ----------

// Stops the current test with a message if the condition is false.
void check(bool condition, const string& message) {
    if (!condition) {
        throw runtime_error(message);
    }
}

// Deploys a fresh contract for the current test.
void new_contract(uint64_t capacity = 3) {
    contract = deploy_tickets(organizer, inspector, PRICE, capacity);
}

// Sends a transaction to the current contract and returns the receipt.
string send(const string& from, const string& function_id, const string& args = "", uint64_t value = 0) {
    return send_transaction(from, contract, function_id + args, value);
}

uint64_t state() { return read_number(contract, GET_STATE); }
uint64_t sold() { return read_number(contract, GET_SOLD); }
uint64_t ticket_of(const string& person) { return read_number(contract, GET_TICKET, address_arg(person)); }
uint64_t money_in_contract() { return get_balance(contract); }

// True if the transaction with this receipt emitted the event.
bool has_event(const string& receipt, const string& event_id) {
    return receipt.find(event_id) != string::npos;
}

// The call must be rejected with the contract error `error_name` (for example "NotOrganizer"),
// and the rejected call must not change the state, the sold count or the money in the contract.
void expect_error(const string& error_name, const string& from, const string& function_id,
                  const string& args = "", uint64_t value = 0) {
    uint64_t state_before = state();
    uint64_t sold_before = sold();
    uint64_t money_before = money_in_contract();

    string message = "";
    try {
        send(from, function_id, args, value);
    } catch (const exception& error) {
        message = error.what();
    }

    check(message != "", "expected error " + error_name + ", but the call succeeded");
    check(message.find(error_name) != string::npos, "expected error " + error_name + ", node said: " + message);
    check(state() == state_before, error_name + ": the state changed");
    check(sold() == sold_before, error_name + ": the sold count changed");
    check(money_in_contract() == money_before, error_name + ": the money in the contract changed");
}

// Deploying with these settings must fail with the contract error `error_name`.
void expect_deploy_error(const string& error_name, const string& the_inspector, uint64_t price, uint64_t capacity) {
    string message = "";
    try {
        deploy_tickets(organizer, the_inspector, price, capacity);
    } catch (const exception& error) {
        message = error.what();
    }
    check(message.find(error_name) != string::npos, "deployment should fail with " + error_name + ", got: " + message);
}

// ---------- tests ----------

void test_deployment_saves_settings() {
    new_contract();
    check(read_address(contract, GET_ORGANIZER) == organizer, "organizer is the deployer");
    check(read_address(contract, GET_INSPECTOR) == inspector, "inspector is saved");
    check(read_number(contract, GET_PRICE) == PRICE, "price is saved");
    check(read_number(contract, GET_CAPACITY) == 3, "capacity is saved");
    check(state() == CREATED, "starts in Created");
    check(sold() == 0, "nothing sold yet");
    check(read_number(contract, GET_WITHDRAWN) == 0, "nothing withdrawn yet");
}

void test_deployment_rejects_bad_settings() {
    expect_deploy_error("InvalidInspector", "0x0000000000000000000000000000000000000000", PRICE, 3);
    expect_deploy_error("InvalidInspector", organizer, PRICE, 3);
    expect_deploy_error("InvalidPrice", inspector, 0, 3);
    expect_deploy_error("InvalidCapacity", inspector, PRICE, 0);
}

void test_happy_path() {
    new_contract();
    check(has_event(send(organizer, OPEN_SALES), EVENT_SALES_OPENED), "SalesOpened event");

    uint64_t alice_before = get_balance(alice);
    string receipt = send(alice, BUY_TICKET, "", PRICE);
    check(has_event(receipt, EVENT_TICKET_BOUGHT), "TicketBought event");
    check(get_balance(alice) == alice_before - PRICE - fee_of(receipt), "Alice paid the price plus the fee");
    send(bob, BUY_TICKET, "", PRICE);
    check(sold() == 2, "two tickets sold");
    check(money_in_contract() == 2 * PRICE, "the contract holds the money of two tickets");
    check(ticket_of(alice) == VALID, "Alice has a valid ticket");

    check(has_event(send(organizer, OPEN_GATES), EVENT_GATES_OPENED), "GatesOpened event");
    check(has_event(send(inspector, CHECK_IN, address_arg(alice)), EVENT_CHECKED_IN), "CheckedIn event");
    check(ticket_of(alice) == USED, "Alice's ticket is used");
    check(ticket_of(bob) == VALID, "Bob's ticket is still valid");

    check(has_event(send(organizer, FINISH_EVENT), EVENT_FINISHED), "EventFinished event");
    uint64_t organizer_before = get_balance(organizer);
    receipt = send(organizer, WITHDRAW);
    check(has_event(receipt, EVENT_WITHDRAWN), "Withdrawn event");
    check(get_balance(organizer) == organizer_before + 2 * PRICE - fee_of(receipt), "organizer got sold * price");
    check(money_in_contract() == 0, "the contract is empty");
    check(read_number(contract, GET_WITHDRAWN) == 1, "withdrawn is set");
    check(state() == FINISHED, "state is Finished");
}

void test_only_the_right_role_can_act() {
    new_contract();
    expect_error("NotOrganizer", alice, OPEN_SALES);
    expect_error("NotOrganizer", inspector, OPEN_SALES);
    send(organizer, OPEN_SALES);
    send(alice, BUY_TICKET, "", PRICE);
    expect_error("NotOrganizer", alice, CANCEL_EVENT);
    expect_error("NotOrganizer", alice, OPEN_GATES);
    send(organizer, OPEN_GATES);
    expect_error("NotInspector", organizer, CHECK_IN, address_arg(alice));
    expect_error("NotInspector", alice, CHECK_IN, address_arg(alice));
    expect_error("NotOrganizer", inspector, FINISH_EVENT);
    send(organizer, FINISH_EVENT);
    expect_error("NotOrganizer", alice, WITHDRAW);
}

void test_wrong_order_is_rejected() {
    new_contract();
    expect_error("WrongState", alice, BUY_TICKET, "", PRICE);   // sales not open yet
    expect_error("WrongState", organizer, OPEN_GATES);
    send(organizer, OPEN_SALES);
    expect_error("WrongState", organizer, OPEN_SALES);         // already open
    expect_error("WrongState", inspector, CHECK_IN, address_arg(alice));
    expect_error("WrongState", organizer, WITHDRAW);
    expect_error("WrongState", alice, REFUND);                  // event not cancelled
    send(organizer, OPEN_GATES);
    expect_error("WrongState", alice, BUY_TICKET, "", PRICE);   // sales are over
    expect_error("WrongState", organizer, CANCEL_EVENT);        // too late to cancel
}

void test_buying_rules() {
    new_contract(2);  // only 2 tickets
    send(organizer, OPEN_SALES);
    expect_error("WrongPayment", alice, BUY_TICKET, "", PRICE - 1);
    expect_error("WrongPayment", alice, BUY_TICKET, "", PRICE + 1);
    expect_error("StaffCannotBuy", organizer, BUY_TICKET, "", PRICE);
    expect_error("StaffCannotBuy", inspector, BUY_TICKET, "", PRICE);
    send(alice, BUY_TICKET, "", PRICE);
    expect_error("AlreadyHasTicket", alice, BUY_TICKET, "", PRICE);
    send(bob, BUY_TICKET, "", PRICE);
    expect_error("SoldOut", carol, BUY_TICKET, "", PRICE);
    check(sold() == 2, "only the two good purchases counted");
    check(money_in_contract() == 2 * PRICE, "only their money is in the contract");
}

void test_ticket_is_checked_in_once() {
    new_contract();
    send(organizer, OPEN_SALES);
    send(alice, BUY_TICKET, "", PRICE);
    send(organizer, OPEN_GATES);
    send(inspector, CHECK_IN, address_arg(alice));
    expect_error("NoValidTicket", inspector, CHECK_IN, address_arg(alice));  // used already
    expect_error("NoValidTicket", inspector, CHECK_IN, address_arg(bob));    // never bought
}

void test_cancel_and_refund_once() {
    new_contract();
    send(organizer, OPEN_SALES);
    send(alice, BUY_TICKET, "", PRICE);
    send(bob, BUY_TICKET, "", PRICE);
    check(has_event(send(organizer, CANCEL_EVENT), EVENT_CANCELLED), "EventCancelled event");

    uint64_t alice_before = get_balance(alice);
    string receipt = send(alice, REFUND);
    check(has_event(receipt, EVENT_REFUNDED), "Refunded event");
    check(get_balance(alice) == alice_before + PRICE - fee_of(receipt), "Alice got the price back");
    check(ticket_of(alice) == REFUNDED, "Alice's ticket is refunded");
    check(money_in_contract() == PRICE, "Bob's money is still in the contract");

    expect_error("NoValidTicket", alice, REFUND);              // second refund
    expect_error("NoValidTicket", carol, REFUND);              // never bought
    expect_error("WrongState", alice, BUY_TICKET, "", PRICE);  // no sales after cancelling
    expect_error("WrongState", organizer, WITHDRAW);           // organizer gets nothing

    send(bob, REFUND);
    check(money_in_contract() == 0, "all money returned");
}

void test_withdraw_only_once() {
    new_contract();
    send(organizer, OPEN_SALES);
    send(alice, BUY_TICKET, "", PRICE);
    send(organizer, OPEN_GATES);
    send(organizer, FINISH_EVENT);
    send(organizer, WITHDRAW);
    expect_error("AlreadyWithdrawn", organizer, WITHDRAW);
}

// A rejected call must also preserve each owner's ticket and the payout flag.
void test_partial_refund_isolation() {
    new_contract();
    send(organizer, OPEN_SALES);
    send(alice, BUY_TICKET, "", PRICE);
    send(bob, BUY_TICKET, "", PRICE);
    send(organizer, CANCEL_EVENT);
    send(bob, REFUND);
    auto check_remaining = [] {
        check(state() == CANCELLED && sold() == 2, "cancellation and sale history are final");
        check(ticket_of(bob) == REFUNDED && ticket_of(alice) == VALID, "one claim remains");
        check(read_number(contract, GET_WITHDRAWN) == 0, "organizer cannot claim refunds");
        check(money_in_contract() == PRICE, "one ticket price remains");
    };
    check_remaining();
    expect_error("WrongState", organizer, OPEN_GATES);
    check_remaining();
    expect_error("WrongState", organizer, WITHDRAW);
    check_remaining();
    expect_error("NoValidTicket", bob, REFUND);
    check_remaining();
    const auto before = get_balance(alice);
    const auto receipt = send(alice, REFUND);
    check(get_balance(alice) == before + PRICE - fee_of(receipt), "remaining buyer paid exactly once");
    check(ticket_of(alice) == REFUNDED && money_in_contract() == 0, "refunds complete");
}

// ---------- running ----------

int passed = 0;
int failed = 0;

void run(const string& name, void test()) {
    try {
        test();
        cout << "  ok    " << name << "\n";
        passed++;
    } catch (const exception& error) {
        cout << "  FAIL  " << name << "\n        " << error.what() << "\n";
        failed++;
    }
}

int main() {
    try {
        vector<string> accounts = get_accounts();
        organizer = accounts[0];
        inspector = accounts[1];
        alice = accounts[2];
        bob = accounts[3];
        carol = accounts[4];
        // Start every run with 10 ETH on each account, so all amounts fit into uint64_t.
        for (int i = 0; i < 5; i++) {
            set_balance(accounts[i], TEN_ETH);
        }
    } catch (const exception& error) {
        cerr << error.what() << "\n";
        return 1;
    }

    run("deployment saves roles, price, capacity and starts in Created", test_deployment_saves_settings);
    run("deployment rejects a bad inspector, zero price and zero capacity", test_deployment_rejects_bad_settings);
    run("happy path: sell, enter, check in, finish, organizer withdraws", test_happy_path);
    run("only the organizer manages the event, only the inspector checks in", test_only_the_right_role_can_act);
    run("actions in the wrong order are rejected", test_wrong_order_is_rejected);
    run("buying checks payment, staff, capacity and one ticket per person", test_buying_rules);
    run("a ticket is checked in once and only if it was bought", test_ticket_is_checked_in_once);
    run("cancelling refunds each ticket holder exactly once", test_cancel_and_refund_once);
    run("the organizer cannot withdraw twice", test_withdraw_only_once);

    run("partial refunds preserve other claims after rejected actions", test_partial_refund_isolation);

    cout << "\n" << passed << " passing, " << failed << " failing\n";
    return failed == 0 ? 0 : 1;
}
