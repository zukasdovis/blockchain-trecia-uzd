// Deploys the demo Tickets contract to the local Hardhat node and prepares the files the web page needs:
//   web/contract.json - the contract address and the chain ID
//   web/Tickets.json  - a copy of the Hardhat artifact, which contains the ABI
// Run it from the lab4 folder, after `npx hardhat build`, while `npx hardhat node` is running.
#include <filesystem>
#include <iostream>
#include "tickets.hpp"

int main() {
    try {
        std::vector<std::string> accounts = get_accounts();
        std::string organizer = accounts[0];
        std::string inspector = accounts[1];
        uint64_t price = 10000000000000000;  // 0.01 ETH in wei
        uint64_t capacity = 3;

        std::string contract = deploy_tickets(organizer, inspector, price, capacity);
        uint64_t chain_id = hex_to_number(get_string(ask_node("eth_chainId", "[]"), "result"));

        std::filesystem::create_directories("web");
        std::filesystem::copy_file(ARTIFACT, "web/Tickets.json", std::filesystem::copy_options::overwrite_existing);
        std::ofstream file("web/contract.json");
        file << "{ \"address\": \"" << contract << "\", \"chainId\": " << chain_id << " }\n";

        std::cout << "Tickets deployed at " << contract << " (chain ID " << chain_id << ")\n";
        std::cout << "price " << price << " wei, capacity " << capacity << ", state Created\n";
        std::cout << "organizer  = account #0 " << organizer << "\n";
        std::cout << "inspector  = account #1 " << inspector << "\n";
        std::cout << "visitors   = accounts #2, #3, #4\n";
        std::cout << "wrote web/contract.json and web/Tickets.json\n";
    } catch (const std::exception& error) {
        std::cerr << "deploy failed: " << error.what() << "\n";
        return 1;
    }
    return 0;
}
