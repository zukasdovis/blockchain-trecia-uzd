// Tickets contract binding used by both the deploy tool and the tests.
#pragma once
#include "eth.hpp"

namespace tickets {

inline const std::string ARTIFACT = "artifacts/contracts/Tickets.sol/Tickets.json";
enum EventState { Created, Sales, Entry, Finished, Cancelled };
enum TicketState { None, Valid, Used, Refunded };

// Deploys Tickets(inspector, price, capacity) from `organizer`; returns {address, receipt}.
inline std::pair<std::string, std::string> deploy(const std::string& organizer, const std::string& inspector,
                                                  eth::u128 price, eth::u128 capacity) {
    std::string artifact = eth::read_file(ARTIFACT);
    std::string code = eth::unquote(eth::json_get(artifact, "bytecode")).substr(2);
    std::string receipt = eth::send_tx(organizer, "", code + eth::addr_word(inspector) + eth::uint_word(price) + eth::uint_word(capacity));
    return {eth::unquote(eth::json_get(receipt, "contractAddress")), receipt};
}

inline std::string abi() { return eth::json_get(eth::read_file(ARTIFACT), "abi"); }

struct Contract {
    std::string address;

    // State-changing call from `from`; returns the receipt or throws eth::RpcError on revert.
    std::string send(const std::string& from, const std::string& signature, const std::string& args = "", eth::u128 value = 0) const {
        return eth::send_tx(from, address, eth::selector(signature) + args, value);
    }
    eth::u128 read(const std::string& signature, const std::string& args = "") const {
        return eth::hex_to_u128(eth::call(address, eth::selector(signature) + args));
    }
    std::string read_address(const std::string& signature) const {
        return "0x" + eth::call(address, eth::selector(signature)).substr(2 + 24);
    }
    int state() const { return static_cast<int>(read("state()")); }
    eth::u128 sold() const { return read("sold()"); }
    int ticket(const std::string& who) const { return static_cast<int>(read("tickets(address)", eth::addr_word(who))); }
};

}  // namespace tickets
