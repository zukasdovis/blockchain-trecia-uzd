// Minimal Ethereum JSON-RPC client for the local Hardhat node: Keccak-256, ABI words, transactions, calls.
// The node unlocks its test accounts, so transactions are sent with eth_sendTransaction and no key is ever handled here.
#pragma once
#include <curl/curl.h>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace eth {

inline const std::string RPC_URL = "http://127.0.0.1:8545";
using u128 = unsigned __int128;  // balances in wei exceed 64 bits (10000 ETH = 1e22 wei)

// ---------- Keccak-256 (Ethereum variant: padding byte 0x01, not SHA3's 0x06) ----------
inline void keccak_f(uint64_t s[25]) {
    static const uint64_t RC[24] = {
        0x0000000000000001ULL, 0x0000000000008082ULL, 0x800000000000808aULL, 0x8000000080008000ULL,
        0x000000000000808bULL, 0x0000000080000001ULL, 0x8000000080008081ULL, 0x8000000000008009ULL,
        0x000000000000008aULL, 0x0000000000000088ULL, 0x0000000080008009ULL, 0x000000008000000aULL,
        0x000000008000808bULL, 0x800000000000008bULL, 0x8000000000008089ULL, 0x8000000000008003ULL,
        0x8000000000008002ULL, 0x8000000000000080ULL, 0x000000000000800aULL, 0x800000008000000aULL,
        0x8000000080008081ULL, 0x8000000000008080ULL, 0x0000000080000001ULL, 0x8000000080008008ULL};
    static const int ROT[24] = {1, 3, 6, 10, 15, 21, 28, 36, 45, 55, 2, 14, 27, 41, 56, 8, 25, 43, 62, 18, 39, 61, 20, 44};
    static const int PI[24] = {10, 7, 11, 17, 18, 3, 5, 16, 8, 21, 24, 4, 15, 23, 19, 13, 12, 2, 20, 14, 22, 9, 6, 1};
    auto rotl = [](uint64_t x, int n) { return (x << n) | (x >> (64 - n)); };
    for (int r = 0; r < 24; r++) {
        uint64_t bc[5], t;
        for (int i = 0; i < 5; i++) bc[i] = s[i] ^ s[i + 5] ^ s[i + 10] ^ s[i + 15] ^ s[i + 20];
        for (int i = 0; i < 5; i++) {
            t = bc[(i + 4) % 5] ^ rotl(bc[(i + 1) % 5], 1);
            for (int j = 0; j < 25; j += 5) s[j + i] ^= t;
        }
        t = s[1];
        for (int i = 0; i < 24; i++) {
            int j = PI[i];
            bc[0] = s[j];
            s[j] = rotl(t, ROT[i]);
            t = bc[0];
        }
        for (int j = 0; j < 25; j += 5) {
            for (int i = 0; i < 5; i++) bc[i] = s[j + i];
            for (int i = 0; i < 5; i++) s[j + i] ^= (~bc[(i + 1) % 5]) & bc[(i + 2) % 5];
        }
        s[0] ^= RC[r];
    }
}

// shortcut: lanes are read in host byte order, correct only on little-endian CPUs (x86, ARM), fine for this lab.
inline std::string keccak256(const std::string& in) {
    uint64_t s[25] = {0};
    auto* b = reinterpret_cast<uint8_t*>(s);
    const size_t rate = 136;
    size_t i = 0;
    for (; in.size() - i >= rate; i += rate) {
        for (size_t k = 0; k < rate; k++) b[k] ^= static_cast<uint8_t>(in[i + k]);
        keccak_f(s);
    }
    size_t rem = in.size() - i;
    for (size_t k = 0; k < rem; k++) b[k] ^= static_cast<uint8_t>(in[i + k]);
    b[rem] ^= 0x01;
    b[rate - 1] ^= 0x80;
    keccak_f(s);
    return std::string(reinterpret_cast<char*>(b), 32);
}

inline std::string to_hex(const std::string& bytes) {
    static const char* d = "0123456789abcdef";
    std::string out;
    for (unsigned char c : bytes) { out += d[c >> 4]; out += d[c & 15]; }
    return out;
}

// 4-byte function / custom error selector, e.g. selector("transfer(address,uint256)") == "a9059cbb".
inline std::string selector(const std::string& signature) { return to_hex(keccak256(signature)).substr(0, 8); }
inline std::string topic(const std::string& event_signature) { return "0x" + to_hex(keccak256(event_signature)); }

// ---------- numbers and ABI words ----------
inline u128 hex_to_u128(std::string h) {
    if (!h.empty() && h.front() == '"') h = h.substr(1, h.size() - 2);
    if (h.rfind("0x", 0) == 0) h = h.substr(2);
    if (h.size() > 64 || h.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
        throw std::runtime_error("not a hex number: " + h);
    h.erase(0, h.find_first_not_of('0'));
    if (h.size() > 32) throw std::runtime_error("number does not fit in 128 bits");
    u128 v = 0;
    for (char c : h) v = v * 16 + static_cast<u128>(std::isdigit(static_cast<unsigned char>(c)) ? c - '0' : std::tolower(c) - 'a' + 10);
    return v;
}

inline std::string u128_hex(u128 v) {  // JSON-RPC quantity: "0x" with no leading zeros
    if (v == 0) return "0x0";
    std::string s;
    while (v) { s.insert(s.begin(), "0123456789abcdef"[static_cast<int>(v % 16)]); v /= 16; }
    return "0x" + s;
}

inline std::string u128_dec(u128 v) {
    if (v == 0) return "0";
    std::string s;
    while (v) { s.insert(s.begin(), static_cast<char>('0' + static_cast<int>(v % 10))); v /= 10; }
    return s;
}

inline std::string uint_word(u128 v) {
    std::string h = u128_hex(v).substr(2);
    return std::string(64 - h.size(), '0') + h;
}

inline std::string addr_word(const std::string& addr) {
    std::string a = addr.substr(2);
    for (auto& c : a) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return std::string(24, '0') + a;
}

// ---------- tiny JSON reading (only what the node returns) ----------
// Raw JSON value starting at s[i]: a string (with quotes), an object/array (with nesting) or a scalar.
inline std::string json_value(const std::string& s, size_t i) {
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) i++;
    size_t start = i;
    int depth = 0;
    bool in_str = false;
    for (; i < s.size(); i++) {
        char c = s[i];
        if (in_str) {
            if (c == '\\') i++;
            else if (c == '"') { in_str = false; if (depth == 0) return s.substr(start, i + 1 - start); }
            continue;
        }
        if (c == '"') in_str = true;
        else if (c == '{' || c == '[') depth++;
        else if (c == '}' || c == ']') {
            if (depth == 0) return s.substr(start, i - start);
            if (--depth == 0) return s.substr(start, i + 1 - start);
        } else if (c == ',' && depth == 0) return s.substr(start, i - start);
    }
    return s.substr(start);
}

// Value of the first "key" in s. Enough here because the keys we read are unique in node responses.
inline std::string json_get(const std::string& s, const std::string& key) {
    size_t p = s.find("\"" + key + "\"");
    if (p == std::string::npos) throw std::runtime_error("missing JSON key \"" + key + "\" in: " + s.substr(0, 300));
    p = s.find(':', p + key.size() + 2);
    return json_value(s, p + 1);
}

inline std::string unquote(const std::string& v) {
    return v.size() >= 2 && v.front() == '"' ? v.substr(1, v.size() - 2) : v;
}

// ---------- JSON-RPC ----------
struct RpcError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

inline size_t on_data(char* p, size_t size, size_t n, void* out) {
    static_cast<std::string*>(out)->append(p, size * n);
    return size * n;
}

inline std::string http_post(const std::string& body) {
    CURL* c = curl_easy_init();
    if (!c) throw std::runtime_error("curl_easy_init failed");
    std::string out;
    curl_slist* headers = curl_slist_append(nullptr, "Content-Type: application/json");
    curl_easy_setopt(c, CURLOPT_URL, RPC_URL.c_str());
    curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(c, CURLOPT_POSTFIELDS, body.c_str());
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &out);
    CURLcode rc = curl_easy_perform(c);
    curl_slist_free_all(headers);
    curl_easy_cleanup(c);
    if (rc != CURLE_OK)
        throw std::runtime_error("cannot reach the node at " + RPC_URL + " (" + curl_easy_strerror(rc) + "); is `npx hardhat node` running?");
    return out;
}

// Returns the raw JSON "result"; throws RpcError with the node's error object (includes revert reason).
inline std::string rpc(const std::string& method, const std::string& params = "[]") {
    std::string resp = http_post(R"({"jsonrpc":"2.0","id":1,"method":")" + method + R"(","params":)" + params + "}");
    if (resp.find("\"result\"") == std::string::npos) {
        if (resp.find("\"error\"") != std::string::npos) throw RpcError(json_get(resp, "error"));
        throw std::runtime_error("unexpected node response: " + resp.substr(0, 300));
    }
    return json_get(resp, "result");
}

inline std::vector<std::string> accounts() {
    std::string list = rpc("eth_accounts");
    std::vector<std::string> out;
    std::regex addr("0x[0-9a-fA-F]{40}");
    for (std::sregex_iterator it(list.begin(), list.end(), addr), end; it != end; ++it) out.push_back(it->str());
    return out;
}

inline u128 balance(const std::string& addr) { return hex_to_u128(rpc("eth_getBalance", R"([")" + addr + R"(","latest"])")); }

// Sends a transaction (to empty = contract creation) and returns its receipt; a revert throws RpcError.
inline std::string send_tx(const std::string& from, const std::string& to, const std::string& data_hex, u128 value = 0) {
    std::string tx = R"({"from":")" + from + "\"";
    if (!to.empty()) tx += R"(,"to":")" + to + "\"";
    tx += R"(,"data":"0x)" + data_hex + R"(","value":")" + u128_hex(value) + "\"}";
    std::string hash = unquote(rpc("eth_sendTransaction", "[" + tx + "]"));
    std::string receipt = rpc("eth_getTransactionReceipt", R"([")" + hash + R"("])");
    if (unquote(json_get(receipt, "status")) != "0x1") throw RpcError("transaction failed: " + hash);
    return receipt;
}

// Read-only call (eth_call): runs on the node, creates no transaction and costs no fee.
inline std::string call(const std::string& to, const std::string& data_hex) {
    return unquote(rpc("eth_call", R"([{"to":")" + to + R"(","data":"0x)" + data_hex + R"("},"latest"])"));
}

inline u128 fee(const std::string& receipt) {
    return hex_to_u128(json_get(receipt, "gasUsed")) * hex_to_u128(json_get(receipt, "effectiveGasPrice"));
}

inline std::string read_file(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot open " + path + " (run `npx hardhat build` first)");
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

}  // namespace eth
