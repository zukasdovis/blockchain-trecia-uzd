# Local DApp receipts · 16 December 2026

Hardhat 31337. The first deployment was already running when the browser check began. The second was deployed with the C++ program on the same node. All other rows are user-confirmed MetaMask transactions. Hashes refer to this local chain only. The DApp and wallet rejections submitted no transactions.

- Blocks 1–7 · `0x5FbDB2315678afecb367f032d93F642f64180aa3`
- Blocks 8–12 · `0x5FC8d32690cc91D4c39d9d3abcBD16989F875707`

| Block | Account | Action | Status | Gas used | Contract ETH after | Transaction |
|---|---|---|---|---:|---:|---|
| 1 | #0 | deploy | 1 | 1384432 | 0.0 | 0x49a82175b8e0777533859d16d6fbb8819ecd07bbbbd9744cc9ead3042a28c2c0 |
| 2 | #0 | openSales | 1 | 44484 | 0.0 | 0x36db61828f958d30a40a60fe581b564a8f13478ced97784fcccbf1f9ff6ba441 |
| 3 | #2 | buyTicket | 1 | 70111 | 0.01 | 0xf5ad8aef9ab10ba067530b8def22f067a45f2fe285ee21e5dffd91be3dae174a |
| 4 | #0 | openGates | 1 | 29874 | 0.01 | 0x7138fd1338c097c100ae152837302c359176ec247018cdc3a14424affa043127 |
| 5 | #1 | checkIn | 1 | 30840 | 0.01 | 0x3c4ce5a1f6986323cf661f13e65e2dcfbbb2e490d8fe3e41ebd5292aaf88c59f |
| 6 | #0 | finishEvent | 1 | 27408 | 0.01 | 0x88464a4c8e4d3e2d85630517e9291385724e16adb86a9b4bdc0a33e2944a0f95 |
| 7 | #0 | withdraw | 1 | 56892 | 0.0 | 0x83ddd2eca3096b13758e3c126f14a89a11cf1d55cbc2a15eda0b353a467f34d1 |
| 8 | #0 | deploy | 1 | 1384432 | 0.0 | 0x5f1d86a90d66b07d6084dc2d89c4d773913428a8b974aeef2750cd26eae46d20 |
| 9 | #0 | openSales | 1 | 44484 | 0.0 | 0xc8f87b09abc4b283408ed9a59789ca2726b2c1b64db68f11ac46fb561ed8e518 |
| 10 | #2 | buyTicket | 1 | 70111 | 0.01 | 0x229a9cbeafb967ca794c5dd6b7bb570105c20e21491fdd2d59de3574c43ac024 |
| 11 | #0 | cancelEvent | 1 | 27628 | 0.01 | 0xd81d79a07ad8c586367e6116a710d4a6867275c8cf7ae094eb1fd3e422508c32 |
| 12 | #2 | refund | 1 | 37668 | 0.0 | 0xfc8cfddf327d39d174f1b3b4d5c80a11f841533e13deb54a611c0d5e39b13d7a |

At blocks 7 and 12 the recipient balance after the transaction minus the previous block balance plus the receipt fee equalled 10,000,000,000,000,000 wei each time. The final tickets were Used and Refunded respectively. Only the first contract marked its organizer payout as withdrawn.
