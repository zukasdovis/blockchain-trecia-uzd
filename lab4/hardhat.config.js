import { defineConfig } from "hardhat/config";

// Hardhat is used only to compile the contract and run the local node; deploy and tests are in C++ (cpp/).
export default defineConfig({
    solidity: "0.8.28",
});
