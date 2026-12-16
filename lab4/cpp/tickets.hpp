// Everything about our Tickets contract that the C++ programs need.
#pragma once
#include "node.hpp"

// The file Hardhat writes when it compiles Tickets.sol. It holds the bytecode and the ABI.
const std::string ARTIFACT = "artifacts/contracts/Tickets.sol/Tickets.json";

// Function IDs.
// A transaction calls a function by its 4-byte ID: the first 4 bytes of keccak256("name(argument types)").
// The compiler lists them in artifacts/build-info/*.output.json under "methodIdentifiers".
// If you rename a function or change its arguments, rebuild and copy the new ID from there.
const std::string OPEN_SALES = "f7ca892a";    // openSales()
const std::string BUY_TICKET = "edca914c";    // buyTicket()
const std::string CANCEL_EVENT = "fb6c9537";  // cancelEvent()
const std::string REFUND = "590e1ae3";        // refund()
const std::string OPEN_GATES = "69642ed4";    // openGates()
const std::string CHECK_IN = "d9a59e33";      // checkIn(address)
const std::string FINISH_EVENT = "7e65b543";  // finishEvent()
const std::string WITHDRAW = "3ccfd60b";      // withdraw()

// Getters: read-only functions, called with eth_call.
const std::string GET_ORGANIZER = "61203265";  // organizer()
const std::string GET_INSPECTOR = "ed2cee9e";  // inspector()
const std::string GET_PRICE = "a035b1fe";      // price()
const std::string GET_CAPACITY = "5cfc1a51";   // capacity()
const std::string GET_SOLD = "02c7e7af";       // sold()
const std::string GET_STATE = "c19d93fb";      // state()
const std::string GET_TICKET = "6dcbf2a3";     // tickets(address)
const std::string GET_WITHDRAWN = "c80ec522";  // withdrawn()

// Event IDs: keccak256("EventName(argument types)").
// A receipt contains this ID in its logs when the contract emitted that event.
const std::string EVENT_SALES_OPENED = "0xa233be964e9ae4a4a047824571ca28b43a901a3188f61eb5f6bf519bbf8dd594";
const std::string EVENT_TICKET_BOUGHT = "0x985d112c54c7518a49841fc37640d9ded60112ea7370ca9129c8ed33c3607bc7";
const std::string EVENT_CANCELLED = "0xc423524f667a9459893f10159c8a95981a43fb77edd414f6325d8439604ad418";
const std::string EVENT_REFUNDED = "0xd7dee2702d63ad89917b6a4da9981c90c4d24f8c2bdfd64c604ecae57d8d0651";
const std::string EVENT_GATES_OPENED = "0x5a4560710218f5e87c3b4e28e3405d9970426dbe08031a25b9720daf654269ba";
const std::string EVENT_CHECKED_IN = "0x591c0e1d11c1207ddcaf435e99150cb7d9c849a2c6d5eae9547cd518cef6a8cd";
const std::string EVENT_FINISHED = "0xfe33b4a75ebb113e8e3f5f2478a2f0d1c32887132e3526c6fcbeb425e8dc1229";
const std::string EVENT_WITHDRAWN = "0x7084f5476618d8e60b11ef0d7d3f06914655adb8793e28ff7f018d4c76d505d5";

// Event states, numbered in the same order as the EventState enum in Tickets.sol.
const int CREATED = 0, SALES = 1, ENTRY = 2, FINISHED = 3, CANCELLED = 4;
// Ticket states, numbered in the same order as the TicketState enum.
const int NO_TICKET = 0, VALID = 1, USED = 2, REFUNDED = 3;

// Deploys a new Tickets contract from `organizer` and returns its address.
// The deployment data is the compiled bytecode followed by the constructor arguments.
std::string deploy_tickets(const std::string& organizer, const std::string& inspector, uint64_t price, uint64_t capacity) {
    std::string bytecode = get_string(read_file(ARTIFACT), "bytecode").substr(2);  // drop the "0x"
    std::string data = bytecode + address_arg(inspector) + number_arg(price) + number_arg(capacity);
    std::string receipt = send_transaction(organizer, "", data);
    return get_string(receipt, "contractAddress");
}

// Reads a getter that returns a number, for example read_number(contract, GET_SOLD).
uint64_t read_number(const std::string& contract, const std::string& function_id, const std::string& args = "") {
    return hex_to_number(call(contract, function_id + args));
}

// Reads a getter that returns an address. The answer is "0x" + 64 characters; the address is the last 40.
std::string read_address(const std::string& contract, const std::string& function_id) {
    return "0x" + call(contract, function_id).substr(26);
}
