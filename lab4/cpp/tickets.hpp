// Everything about our Tickets contract that the C++ programs need.
#pragma once
#include "node.hpp"

using namespace std;

// The file Hardhat writes when it compiles Tickets.sol. It holds the bytecode and the ABI.
const string ARTIFACT = "artifacts/contracts/Tickets.sol/Tickets.json";

// Function IDs.
// A transaction calls a function by its 4-byte ID: the first 4 bytes of keccak256("name(argument types)").
// The compiler lists them in artifacts/build-info/*.output.json under "methodIdentifiers".
// If you rename a function or change its arguments, rebuild and copy the new ID from there.
const string OPEN_SALES = "f7ca892a";    // openSales()
const string BUY_TICKET = "edca914c";    // buyTicket()
const string CANCEL_EVENT = "fb6c9537";  // cancelEvent()
const string REFUND = "590e1ae3";        // refund()
const string OPEN_GATES = "69642ed4";    // openGates()
const string CHECK_IN = "d9a59e33";      // checkIn(address)
const string FINISH_EVENT = "7e65b543";  // finishEvent()
const string WITHDRAW = "3ccfd60b";      // withdraw()

// Getters: read-only functions, called with eth_call.
const string GET_ORGANIZER = "61203265";  // organizer()
const string GET_INSPECTOR = "ed2cee9e";  // inspector()
const string GET_PRICE = "a035b1fe";      // price()
const string GET_CAPACITY = "5cfc1a51";   // capacity()
const string GET_SOLD = "02c7e7af";       // sold()
const string GET_STATE = "c19d93fb";      // state()
const string GET_TICKET = "6dcbf2a3";     // tickets(address)
const string GET_WITHDRAWN = "c80ec522";  // withdrawn()

// Event IDs: keccak256("EventName(argument types)").
// A receipt contains this ID in its logs when the contract emitted that event.
const string EVENT_SALES_OPENED = "0xa233be964e9ae4a4a047824571ca28b43a901a3188f61eb5f6bf519bbf8dd594";
const string EVENT_TICKET_BOUGHT = "0x985d112c54c7518a49841fc37640d9ded60112ea7370ca9129c8ed33c3607bc7";
const string EVENT_CANCELLED = "0xc423524f667a9459893f10159c8a95981a43fb77edd414f6325d8439604ad418";
const string EVENT_REFUNDED = "0xd7dee2702d63ad89917b6a4da9981c90c4d24f8c2bdfd64c604ecae57d8d0651";
const string EVENT_GATES_OPENED = "0x5a4560710218f5e87c3b4e28e3405d9970426dbe08031a25b9720daf654269ba";
const string EVENT_CHECKED_IN = "0x591c0e1d11c1207ddcaf435e99150cb7d9c849a2c6d5eae9547cd518cef6a8cd";
const string EVENT_FINISHED = "0xfe33b4a75ebb113e8e3f5f2478a2f0d1c32887132e3526c6fcbeb425e8dc1229";
const string EVENT_WITHDRAWN = "0x7084f5476618d8e60b11ef0d7d3f06914655adb8793e28ff7f018d4c76d505d5";

// Event states, numbered in the same order as the EventState enum in Tickets.sol.
const int CREATED = 0, SALES = 1, ENTRY = 2, FINISHED = 3, CANCELLED = 4;
// Ticket states, numbered in the same order as the TicketState enum.
const int NO_TICKET = 0, VALID = 1, USED = 2, REFUNDED = 3;

// Deploys a new Tickets contract from `organizer` and returns its address.
// The deployment data is the compiled bytecode followed by the constructor arguments.
string deploy_tickets(const string& organizer, const string& inspector, uint64_t price, uint64_t capacity) {
    string bytecode = get_string(read_file(ARTIFACT), "bytecode").substr(2);  // drop the "0x"
    string data = bytecode + address_arg(inspector) + number_arg(price) + number_arg(capacity);
    string receipt = send_transaction(organizer, "", data);
    return get_string(receipt, "contractAddress");
}

// Reads a getter that returns a number, for example read_number(contract, GET_SOLD).
uint64_t read_number(const string& contract, const string& function_id, const string& args = "") {
    return hex_to_number(call(contract, function_id + args));
}

// Reads a getter that returns an address. The answer is "0x" + 64 characters; the address is the last 40.
string read_address(const string& contract, const string& function_id) {
    return "0x" + call(contract, function_id).substr(26);
}
