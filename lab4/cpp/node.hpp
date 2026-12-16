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

const std::string NODE_URL = "http://127.0.0.1:8545";

// curl calls this for every piece of the answer; we add the piece to our answer string.
size_t save_answer(char* data, size_t size, size_t count, void* answer) {
    ((std::string*)answer)->append(data, size * count);
    return size * count;
}

// Sends a JSON text to the node with an HTTP POST and returns the node's answer.
std::string post_to_node(const std::string& json) {
    CURL* curl = curl_easy_init();
    std::string answer;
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
        throw std::runtime_error("cannot reach the node at " + NODE_URL + ". Is `npx hardhat node` running?");
    }
    return answer;
}

// Finds "key": "value" in a JSON text and returns value. Works for text values only.
// Example: get_string("{\"status\":\"0x1\"}", "status") returns "0x1".
std::string get_string(const std::string& json, const std::string& key) {
    size_t pos = json.find("\"" + key + "\":");
    if (pos == std::string::npos) {
        return "";
    }
    size_t start = json.find('"', pos + key.size() + 3) + 1;  // first character after the opening quote
    size_t end = json.find('"', start);
    return json.substr(start, end - start);
}

// Calls one node method, for example ask_node("eth_accounts", "[]"), and returns the whole answer.
// If the node answers with an error (for example, the contract rejected the call),
// this throws an exception with the node's message.
std::string ask_node(const std::string& method, const std::string& params) {
    std::string request = "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"" + method + "\",\"params\":" + params + "}";
    std::string answer = post_to_node(request);
    if (answer.find("\"error\":") != std::string::npos) {
        throw std::runtime_error(get_string(answer, "message"));
    }
    return answer;
}

// ---------- numbers ----------
// The node writes numbers in hex: "0x1a" means 26.
// uint64_t holds up to about 18 ETH in wei, which is enough because the tests give accounts 10 ETH each.
uint64_t hex_to_number(const std::string& hex) {
    return std::stoull(hex, nullptr, 16);
}

std::string number_to_hex(uint64_t number) {
    char text[32];
    snprintf(text, sizeof(text), "0x%llx", (unsigned long long)number);
    return text;
}

// Contract arguments are always 32 bytes = 64 hex characters, padded with zeros on the left.
std::string number_arg(uint64_t number) {
    char text[65];
    snprintf(text, sizeof(text), "%064llx", (unsigned long long)number);
    return text;
}

std::string address_arg(const std::string& address) {
    return std::string(24, '0') + address.substr(2);  // 24 zeros + 40 address characters, without "0x"
}

// ---------- accounts and balances ----------
std::vector<std::string> get_accounts() {
    std::string answer = ask_node("eth_accounts", "[]");
    std::vector<std::string> accounts;
    size_t pos = answer.find("\"0x");
    while (pos != std::string::npos) {
        accounts.push_back(answer.substr(pos + 1, 42));  // "0x" + 40 hex characters
        pos = answer.find("\"0x", pos + 43);
    }
    return accounts;
}

uint64_t get_balance(const std::string& address) {
    std::string answer = ask_node("eth_getBalance", "[\"" + address + "\",\"latest\"]");
    return hex_to_number(get_string(answer, "result"));
}

// Hardhat-only method: gives an account an exact amount of test ETH.
void set_balance(const std::string& address, uint64_t wei) {
    ask_node("hardhat_setBalance", "[\"" + address + "\",\"" + number_to_hex(wei) + "\"]");
}

// ---------- transactions and reads ----------
// Sends a transaction and returns its receipt as JSON text. The local node mines it immediately.
//   to    = contract address, or "" to create a new contract
//   data  = function ID + arguments, in hex without "0x"
//   value = ETH sent along, in wei
// If the contract rejects the transaction, this throws an exception with the node's message.
std::string send_transaction(const std::string& from, const std::string& to, const std::string& data, uint64_t value = 0) {
    std::string tx = "{\"from\":\"" + from + "\",\"data\":\"0x" + data + "\",\"value\":\"" + number_to_hex(value) + "\"";
    if (to != "") {
        tx += ",\"to\":\"" + to + "\"";
    }
    tx += "}";
    std::string hash = get_string(ask_node("eth_sendTransaction", "[" + tx + "]"), "result");
    std::string receipt = ask_node("eth_getTransactionReceipt", "[\"" + hash + "\"]");
    if (get_string(receipt, "status") != "0x1") {
        throw std::runtime_error("transaction failed: " + hash);
    }
    return receipt;
}

// Reads data from a contract with eth_call: nothing is mined and nobody pays a fee.
// Returns the answer in hex, for example "0x000...0003".
std::string call(const std::string& to, const std::string& data) {
    std::string answer = ask_node("eth_call", "[{\"to\":\"" + to + "\",\"data\":\"0x" + data + "\"},\"latest\"]");
    return get_string(answer, "result");
}

// The fee a transaction cost, in wei: gasUsed * effectiveGasPrice.
uint64_t fee_of(const std::string& receipt) {
    return hex_to_number(get_string(receipt, "gasUsed")) * hex_to_number(get_string(receipt, "effectiveGasPrice"));
}

std::string read_file(const std::string& path) {
    std::ifstream file(path);
    if (!file) {
        throw std::runtime_error("cannot open " + path + ". Run `npx hardhat build` first.");
    }
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}
