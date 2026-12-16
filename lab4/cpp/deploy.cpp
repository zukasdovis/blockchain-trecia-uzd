// Deploys Tickets to the local Hardhat node and writes web/contract.json (address, chainId, ABI) for the DApp.
// Run from the lab4 folder after `npx hardhat build`, with `npx hardhat node` running.
#include <filesystem>
#include <iostream>
#include "tickets.hpp"

int main() {
    try {
        auto acc = eth::accounts();
        if (acc.size() < 5) throw std::runtime_error("the node must expose at least 5 unlocked accounts");
        const eth::u128 price = 10'000'000'000'000'000;  // 0.01 ETH in wei
        const eth::u128 capacity = 3;
        auto [address, receipt] = tickets::deploy(acc[0], acc[1], price, capacity);
        std::string chain_id = std::to_string(static_cast<long long>(eth::hex_to_u128(eth::rpc("eth_chainId"))));

        std::filesystem::create_directories("web");
        std::ofstream("web/contract.json") << "{\n  \"address\": \"" << address << "\",\n  \"chainId\": " << chain_id
                                           << ",\n  \"abi\": " << tickets::abi() << "\n}\n";

        std::cout << "Tickets deployed at " << address << " (chainId " << chain_id << ", gasUsed "
                  << eth::u128_dec(eth::hex_to_u128(eth::json_get(receipt, "gasUsed"))) << ")\n"
                  << "price " << eth::u128_dec(price) << " wei, capacity " << eth::u128_dec(capacity) << ", state Created\n"
                  << "organizer  (account #0) " << acc[0] << "\n"
                  << "inspector  (account #1) " << acc[1] << "\n"
                  << "visitors   (accounts #2-#4) " << acc[2] << ", " << acc[3] << ", " << acc[4] << "\n"
                  << "wrote web/contract.json\n";
    } catch (const std::exception& e) {
        std::cerr << "deploy failed: " << e.what() << "\n";
        return 1;
    }
}
