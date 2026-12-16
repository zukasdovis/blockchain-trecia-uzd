// Talking to the local Hardhat node.
// The node speaks JSON-RPC: we send it a small JSON text over HTTP and it answers with JSON text.
// The node "unlocks" its 20 test accounts, so it signs our transactions itself:
// this program never needs a private key.
#pragma once
#include <curl/curl.h>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;

const string NODE_URL = "http://127.0.0.1:8545";

// curl calls this for every piece of the answer; we add the piece to our answer string.
size_t save_answer(char* data, size_t size, size_t count, void* answer) {
    ((string*)answer)->append(data, size * count);
    return size * count;
}

// Sends a JSON text to the node with an HTTP POST and returns the node's answer.
string post_to_node(const string& json) {
    CURL* curl = curl_easy_init();
    string answer;
    curl_slist* headers = curl_slist_append(nullptr, "Content-Type: application/json");
    curl_easy_setopt(curl, CURLOPT_URL, NODE_URL.c_str());
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, json.c_str());
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, save_answer);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &answer);
    CURLcode result = curl_easy_perform(curl);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    if (result != CURLE_OK) {
        throw runtime_error("cannot reach the node at " + NODE_URL + ". Is `npx hardhat node` running?");
    }
    return answer;
}

// Finds "key": "value" in a JSON text and returns value. Works for text values only.
// Example: get_string("{\"status\":\"0x1\"}", "status") returns "0x1".
string get_string(const string& json, const string& key) {
    size_t pos = json.find("\"" + key + "\":");
    if (pos == string::npos) {
        return "";
    }
    size_t start = json.find('"', pos + key.size() + 3) + 1;  // first character after the opening quote
    size_t end = json.find('"', start);
    return json.substr(start, end - start);
}

// Calls one node method, for example ask_node("eth_accounts", "[]"), and returns the whole answer.
// If the node answers with an error (for example, the contract rejected the call),
// this throws an exception with the node's message.
string ask_node(const string& method, const string& params) {
    string request = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"" + method + "\",\"params\":" + params + "}";
    string answer = post_to_node(request);
    if (answer.find("\"error\":") != string::npos) {
        throw runtime_error(get_string(answer, "message"));
    }
    return answer;
}

// ---------- numbers ----------
// The node writes numbers in hex: "0x1a" means 26.
// uint64_t holds up to about 18 ETH in wei, which is enough because the tests give accounts 10 ETH each.
uint64_t hex_to_number(const string& hex) {
    return stoull(hex, nullptr, 16);
}

string number_to_hex(uint64_t number) {
    char text[32];
    snprintf(text, sizeof(text), "0x%llx", (unsigned long long)number);
    return text;
}

// Contract arguments are always 32 bytes = 64 hex characters, padded with zeros on the left.
string number_arg(uint64_t number) {
    char text[65];
    snprintf(text, sizeof(text), "%064llx", (unsigned long long)number);
    return text;
}

string address_arg(const string& address) {
    return string(24, '0') + address.substr(2);  // 24 zeros + 40 address characters, without "0x"
}

// ---------- accounts and balances ----------
vector<string> get_accounts() {
    string answer = ask_node("eth_accounts", "[]");
    vector<string> accounts;
    size_t pos = answer.find("\"0x");
    while (pos != string::npos) {
        accounts.push_back(answer.substr(pos + 1, 42));  // "0x" + 40 hex characters
        pos = answer.find("\"0x", pos + 43);
    }
    return accounts;
}

uint64_t get_balance(const string& address) {
    string answer = ask_node("eth_getBalance", "[\"" + address + "\",\"latest\"]");
    return hex_to_number(get_string(answer, "result"));
}

// Hardhat-only method: gives an account an exact amount of test ETH.
void set_balance(const string& address, uint64_t wei) {
    ask_node("hardhat_setBalance", "[\"" + address + "\",\"" + number_to_hex(wei) + "\"]");
}

// ---------- transactions and reads ----------
// Sends a transaction and returns its receipt as JSON text. The local node mines it immediately.
//   to    = contract address, or "" to create a new contract
//   data  = function ID + arguments, in hex without "0x"
//   value = ETH sent along, in wei
// If the contract rejects the transaction, this throws an exception with the node's message.
string send_transaction(const string& from, const string& to, const string& data, uint64_t value = 0) {
    string tx = "{\"from\":\"" + from + "\",\"data\":\"0x" + data + "\",\"value\":\"" + number_to_hex(value) + "\"";
    if (to != "") {
        tx += ",\"to\":\"" + to + "\"";
    }
    tx += "}";
    string hash = get_string(ask_node("eth_sendTransaction", "[" + tx + "]"), "result");
    string receipt = ask_node("eth_getTransactionReceipt", "[\"" + hash + "\"]");
    if (get_string(receipt, "status") != "0x1") {
        throw runtime_error("transaction failed: " + hash);
    }
    return receipt;
}

// Reads data from a contract with eth_call: nothing is mined and nobody pays a fee.
// Returns the answer in hex, for example "0x000...0003".
string call(const string& to, const string& data) {
    string answer = ask_node("eth_call", "[{\"to\":\"" + to + "\",\"data\":\"0x" + data + "\"},\"latest\"]");
    return get_string(answer, "result");
}

// The fee a transaction cost, in wei: gasUsed * effectiveGasPrice.
uint64_t fee_of(const string& receipt) {
    return hex_to_number(get_string(receipt, "gasUsed")) * hex_to_number(get_string(receipt, "effectiveGasPrice"));
}

string read_file(const string& path) {
    ifstream file(path);
    if (!file) {
        throw runtime_error("cannot open " + path + ". Run `npx hardhat build` first.");
    }
    stringstream text;
    text << file.rdbuf();
    return text.str();
}
