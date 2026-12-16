import { defineConfig } from "hardhat/config";
import hardhatEthers from "@nomicfoundation/hardhat-ethers";
import hardhatMocha from "@nomicfoundation/hardhat-mocha";
import hardhatEthersChaiMatchers from "@nomicfoundation/hardhat-ethers-chai-matchers";

export default defineConfig({
    plugins: [hardhatEthers, hardhatMocha, hardhatEthersChaiMatchers],
    solidity: "0.8.28",
    networks: {
        // Atskiras `npx hardhat node` procesas, kad sutartis liktų pasiekiama sąsajai.
        localhost: {
            type: "http",
            chainType: "l1",
            url: "http://127.0.0.1:8545",
        },
    },
});
