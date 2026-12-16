// Deploys the demo Tickets contract to the local Hardhat node and prepares the files the web page needs:
//   web/contract.json - the contract address and the chain ID
//   web/Tickets.json  - a copy of the Hardhat artifact, which contains the ABI
// Run it from the lab4 folder, after `npx hardhat build`, while `npx hardhat node` is running.
#include <filesystem>
#include <iostream>
#include "tickets.hpp"

using namespace std;

int main() {
    try {
        vector<string> accounts = get_accounts();
        string organizer = accounts[0];
        string inspector = accounts[1];
        uint64_t price = 10000000000000000;  // 0.01 ETH in wei
        uint64_t capacity = 3;

        string contract = deploy_tickets(organizer, inspector, price, capacity);
        uint64_t chain_id = hex_to_number(get_string(ask_node("eth_chainId", "[]"), "result"));

        filesystem::create_directories("web");
        filesystem::copy_file(ARTIFACT, "web/Tickets.json", filesystem::copy_options::overwrite_existing);
        ofstream file("web/contract.json");
        file << "{ \"address\": \"" << contract << "\", \"chainId\": " << chain_id << " }\n";

        cout << "Tickets deployed at " << contract << " (chain ID " << chain_id << ")\n";
        cout << "price " << price << " wei, capacity " << capacity << ", state Created\n";
        cout << "organizer  = account #0 " << organizer << "\n";
        cout << "inspector  = account #1 " << inspector << "\n";
        cout << "visitors   = accounts #2, #3, #4\n";
        cout << "wrote web/contract.json and web/Tickets.json\n";
    } catch (const exception& error) {
        cerr << "deploy failed: " << error.what() << "\n";
        return 1;
    }
    return 0;
}
