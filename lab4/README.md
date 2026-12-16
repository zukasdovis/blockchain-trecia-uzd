# Assignment 4: Event tickets smart contract and DApp

Two-person project: Dovydas (v0.1: model, contract, C++ deploy and tests) and Jonas (v0.2–v0.3: DApp, MetaMask, AI review).
The contract is in Solidity, as the assignment requires. The C++ deployer and original tests use JSON-RPC. The web client uses ethers and MetaMask. Additional tests use Hardhat and Node.js.

## Problem

An organizer sells tickets for a single event. Visitors pay for them in advance, so they need a guarantee that the money comes back if the event is cancelled. The organizer needs a guarantee that each ticket is used only once. The contract holds the ticket money until the event either takes place or is cancelled.

This replaces the base trade model (seller, buyer, courier), as required for pairs.

## Participants and rights

| Role | Account (local node) | Can do |
|---|---|---|
| Organizer | #0, the deployer | `openSales`, `cancelEvent` (before entry), `openGates`, `finishEvent`, `withdraw` |
| Inspector | #1, set at deployment | `checkIn(visitor)` at the gate |
| Visitor | #2–#5, any other address | `buyTicket` (pays the exact price), `refund` after a cancellation |

- The organizer and inspector cannot buy tickets (`StaffCannotBuy`). This prevents the inspector from admitting themselves and the organizer from paying themselves.
- The inspector must be a different, non-zero address from the organizer (`InvalidInspector`).

## States

Event: `Created → Sales → Entry → Finished`, or `Created/Sales → Cancelled`. Both `Finished` and `Cancelled` are final.

Ticket per address: `None → Valid → Used`, or `Valid → Refunded`. An address holds at most one ticket.

## Main actions

This is the equivalent of the trade model's action list.

1. Deployment sets the inspector, the price (in wei) and the capacity. The deploy program uses 0.01 ETH and capacity 3.
2. `openSales()`: the organizer starts sales.
3. `buyTicket()`: a visitor pays exactly `price` wei and gets a `Valid` ticket, while `sold < capacity`.
4. `openGates()`: the organizer closes sales and opens entry.
5. `checkIn(visitor)`: the inspector marks a `Valid` ticket as `Used`, once.
6. `finishEvent()`: the organizer ends the event.
7. `withdraw()`: the organizer receives `sold * price`, once.
8. Failure path: `cancelEvent()` (organizer, only in `Created` or `Sales`), then `refund()`, where each holder of a `Valid` ticket gets `price` back once.

Every state change emits an event: `SalesOpened`, `TicketBought`, `GatesOpened`, `CheckedIn`, `EventFinished`, `Withdrawn`, `EventCancelled`, `Refunded`. Public getters let anyone read `organizer`, `inspector`, `price`, `capacity`, `sold`, `state`, `tickets(address)` and `withdrawn`.

## Sequence diagram

```mermaid
sequenceDiagram
    actor O as Organizer
    actor V as Visitor
    actor I as Inspector
    participant C as Tickets contract

    O->>C: deploy(inspector, price, capacity)
    O->>C: openSales()
    V->>C: buyTicket() + price wei
    C-->>V: ticket Valid, TicketBought
    alt event takes place
        O->>C: openGates()
        I->>C: checkIn(visitor)
        C-->>I: ticket Used, CheckedIn
        O->>C: finishEvent()
        O->>C: withdraw()
        C-->>O: sold * price wei, Withdrawn
    else event cancelled (before gates open)
        O->>C: cancelEvent()
        V->>C: refund()
        C-->>V: price wei, ticket Refunded
    end
```

The organizer deploys the contract and opens sales. Each visitor sends exactly the ticket price and the contract keeps the money. From there, one of two things happens:

- **The event takes place.** The organizer opens the gates, which stops sales and cancellation. The inspector checks visitors in, and a ticket can be used only once. After the event the organizer withdraws the money of all sold tickets, once.
- **The event is cancelled** before the gates open. Each visitor pulls their own refund. A refund is a separate call by the visitor, so one failing visitor cannot block the others.

## What the contract guarantees and what it does not

The contract guarantees:

- Only the right role can call each function, and only in the right state. Payments must be exact, and the contract cannot be oversold.
- A rejected call reverts and changes nothing.
- Money is either refundable to visitors (`Cancelled`) or payable to the organizer (`Finished`), never both, and each payout happens once.
- Payouts set their flags before sending ETH (checks-effects-interactions), so calling again finds `Refunded` or `withdrawn` already set.
- Amounts are integer wei.

Assumptions and limits:

- The contract cannot see the real world. It trusts the inspector's check-in and the organizer's "finished".
- The organizer can still announce "finished" for an event that did not really happen. Visitors would then have to resolve that off-chain.
- One ticket per address. A person with several addresses can buy several tickets.
- Tickets cannot be transferred or resold.

If a participant does not act:

- **Organizer never opens sales or gates:** nothing can be bought, or tickets stay valid. If they never cancel, visitors' money stays locked. Deadlines with automatic refunds could be an extension.
- **Inspector is absent:** tickets stay `Valid`. This does not block `finishEvent` and `withdraw`.
- **Visitor never asks for a refund after a cancellation:** their `price` stays in the contract and stays claimable.
- **Organizer never withdraws:** the money stays in the contract.

## Tools and versions (checked 2026-12-16 on Windows 11)

| Tool | Version |
|---|---|
| Solidity compiler | 0.8.28 (evm target cancun) |
| Hardhat (compile and local node) | 3.25.0 |
| Node.js / npm | 26.14.0 / 11.21.3 |
| C++ compiler | g++ 15.2.0 (MSYS2 UCRT64), C++20 |
| libcurl / CMake | from MSYS2 UCRT64 / 4.2.1 |

The local network is the Hardhat node: RPC `http://127.0.0.1:8545`, chain ID `31337`.

The node starts with 20 unlocked test accounts with 10000 test ETH each. The C++ programs send transactions with `eth_sendTransaction` from those accounts, so they never handle a private key.

## Running

Run from the `lab4` folder.

```sh
npm ci                     # installs Hardhat
npx hardhat build          # compiles contracts/Tickets.sol into artifacts/
npm test                   # Solidity and Mocha tests on an isolated network
npm run test:web           # wallet and configuration tests
npm run gas                # separate in-memory network, six receipts
npm run node -- --hostname 127.0.0.1  # terminal 1, keep running
```

In a second terminal, build the C++ programs. On Linux or macOS, drop `-G "MinGW Makefiles"`.

```sh
cmake -S . -B build -G "MinGW Makefiles"
cmake --build build
```

The same build without CMake:

```sh
g++ -std=c++20 -O2 cpp/deploy.cpp -o build/deploy -lcurl
g++ -std=c++20 -O2 cpp/tickets_test.cpp -o build/tickets_test -lcurl
```

Then run the programs:

```sh
./build/tickets_test       # automated tests, each test deploys its own contract
./build/deploy             # deploys the demo contract and writes web/contract.json and web/Tickets.json
```

`deploy` writes two files for the DApp:

- `web/contract.json` holds the contract address and the chain ID.
- `web/Tickets.json` is a copy of the Hardhat artifact. The ABI is in its `abi` field.

Both files are generated, so they are not in git.

Run `npm run web` in terminal 2 after deployment and open [Pulsas](http://127.0.0.1:8080). For another event, run `./build/deploy` from a third terminal in `lab4` on the same node. Reload the page and check the new address. The previous contract remains at its old address. Do not rely on a fixed address after running the C++ tests.

## Code

| File | What it does |
|---|---|
| `contracts/Tickets.sol` | the contract |
| `cpp/node.hpp` | talks to the local node: sends JSON-RPC requests with libcurl, sends transactions, reads with `eth_call`, reads balances, computes the fee (gasUsed × effectiveGasPrice) |
| `cpp/tickets.hpp` | the contract's function and event IDs, its state numbers, and deployment from the Hardhat artifact |
| `cpp/deploy.cpp` | demo deployment and the two files for the web page |
| `cpp/tickets_test.cpp` | automated tests, one plain function per test |

How a C++ program calls a contract function:

- A transaction names the function by its 4-byte ID: the start of keccak256 of `name(argument types)`. Each argument follows the ID as 64 hex characters.
- The IDs are written out in `cpp/tickets.hpp`, copied from the compiler output (`artifacts/build-info/*.output.json`, `methodIdentifiers`). This way the C++ code does not need to compute hashes.
- If you change a function's name or arguments, copy the new ID from that file.

## Test results (v0.1)

```
  ok    deployment saves roles, price, capacity and starts in Created
  ok    deployment rejects a bad inspector, zero price and zero capacity
  ok    happy path: sell, enter, check in, finish, organizer withdraws
  ok    only the organizer manages the event, only the inspector checks in
  ok    actions in the wrong order are rejected
  ok    buying checks payment, staff, capacity and one ticket per person
  ok    a ticket is checked in once and only if it was bought
  ok    cancelling refunds each ticket holder exactly once
  ok    the organizer cannot withdraw twice
  ok    partial refunds preserve other claims after rejected actions

10 passing, 0 failing
```

At the start of each run, the tests give accounts #0–#4 exactly 10 ETH each (`hardhat_setBalance`), so every amount fits in a 64-bit number.

For every rejected call, the tests check:

- the exact custom error (for example `NotOrganizer`, `WrongState`, `NoValidTicket`, `AlreadyWithdrawn`);
- that `state`, `sold` and the contract's ETH balance did not change.

Balances are checked exactly, with the gas fee subtracted: the visitor pays the price, a refund returns the price, and the organizer receives `sold * price`.

## Work split

**Dovydas (v0.1, done):** the model, this README's model sections and the sequence diagram, `Tickets.sol`, the C++ JSON-RPC client, the deploy program and the 9 automated tests.

**Jonas (v0.2)** integrated the web client, local server, wallet and deployment tests, gas measurements, and further contract tests. The ten initial JavaScript contract tests came from Dovydas’s earlier JavaScript implementation. At v0.2 the C++ files and Solidity contract from `e205e47` are unchanged. Jonas used Dovydas’s handoff as a reference and OpenAI Codex to integrate and test the interface, prepare documentation and guide the browser checks. The user confirmed the local MetaMask transactions.

## DApp checks and demo

The server supplies ethers 6.17.0 locally. The UI requests MetaMask via EIP-6963, checks the chain ID and deployed code, and uses the ABI to read `state`, `price`, `capacity`, `sold`, `organizer`, `inspector`, `withdrawn` and `tickets(account)`. It reads the balance with `eth_getBalance`. Account and chain events invalidate the previous view. A preflight call simulates the action, the wallet requests approval, then the app waits for receipt status 1 before displaying success. Solidity enforces every permission.

Use the same node for successive deployments. If a node was restarted and wallet activity is stale, first verify the RPC, chain, address and correct test account. Clear activity data only in the disposable test profile if necessary. After each deploy, reload the page and compare the contract address with the C++ output.

In a separate browser profile use MetaMask with local Hardhat RPC `http://127.0.0.1:8545`, chain ID `31337` and ETH. Import only the disposable local node accounts #0–#4 for this exercise. Never fund those public test accounts on a real network. Connect them using **Prijungti MetaMask**. Compare the active address to the roles shown in **Sutartis ir dalyviai**. A visitor can demonstrate control of the address to the inspector off-chain with a one-time signed message. The DApp does not verify physical identity.

| Account | Button | Contract method |
|---|---|---|
| #0 | Pradėti prekybą | `openSales()` |
| #2 or #3 | Pirkti bilietą | `buyTicket()` with the exact price |
| #0 | Atidaryti vartus | `openGates()` |
| #1 | Pažymėti įėjimą | `checkIn(visitor)` |
| #0 | Užbaigti renginį | `finishEvent()` |
| #0 | Atsiimti pajamas | `withdraw()` |
| #0 | Atšaukti renginį | `cancelEvent()` before entry |
| #2 or #3 | Susigrąžinti pinigus | `refund()` |

**v0.2 automated checks on 2026-12-16.** On macOS arm64 with Node 22.20.0, Solidity 0.8.28 and Apple clang 17, 9 C++ tests, 17 Hardhat tests (2 Solidity, 15 Mocha) and 9 Node tests passed. Port 8545 was already in use, so the C++ test copy used 18545 on the loopback interface. The shipped code retains 8545. After C++ deployment, the client loaded both generated files over HTTP and read the organizer role, price, capacity and initial state from Hardhat. Account selection in automated tests is simulated.

### Browser results · 16 December 2026

Brave on macOS, MetaMask 13.61.0, local chain 31337. The screenshots use a 375 CSS pixel viewport at 2×. Hardhat #0 through #4 corresponded to Imported Account 1 through 5 in this test profile. Check addresses because wallet labels can differ.

| Check | Observed result |
|---|---|
| Wrong network and account changes | Chain 1 displayed the Hardhat warning with actions hidden. Switching back restored the event. Changing account updated the address, role and actions. |
| Open sales, decline, then buy | #0 opened sales. #3 cancelled in MetaMask. The page reported rejection with 0/3 sold. #2 paid 0.01 test ETH, saw a valid ticket and 1/3 sold. The buy action disappeared. |
| Entry | #0 opened the gates. #1 tried #4 without a ticket, admitted #2, then tried #2 again. The two invalid inputs showed distinct messages without requesting signatures. #2 saw a used ticket. |
| Finish and settle | #0 finished and withdrew 0.01 test ETH less gas. The balance reached zero, the payout flag was true and the button disappeared. |
| Cancellation on a fresh deployment | #0 opened sales, #2 bought, #0 cancelled before entry, #2 requested a refund. The ticket became Refunded. The contract balance returned to zero and sold remained 1. The buyer received the full price less refund gas. |

The browser prevents repeat purchases and withdrawals. Direct duplicate calls and refunds for two separate buyers are covered by automated contract tests. [Actual local transaction receipts and balances](docs/browser.md).

| Organizer | Buyer | Inspector | Refund |
|---|---|---|---|
| ![Created](docs/screenshots/Pulsas_375_organizer.png) | ![Valid ticket](docs/screenshots/Pulsas_375_visitor.png) | ![Repeat entry prevented](docs/screenshots/Pulsas_375_inspector.png) | ![Refund complete](docs/screenshots/Pulsas_375_refund.png) |

## v0.3 AI review

**Jonas · OpenAI Codex (ChatGPT), 16 December 2026.** The baseline was tagged v0.2 (`aba98c3`) after the browser checks. The review used the assignment, Dovydas’s handoff, the README, Solidity, UI and tests. The following summarizes the review questions and decisions.

1. **Rights and settlement.** Can a partial refund, a duplicate claim or a late organizer operation affect another buyer’s money? Keep separate buyer-initiated refunds. A loop paying everyone would couple all buyers to each recipient’s ability to receive ETH. The contract already marks the claim or withdrawal before calling the recipient and reverts on a failed transfer. We kept that ordering and the existing failure/retry tests. The C++ helper checked aggregate state but missed individual claims. Added `test_partial_refund_isolation` with two buyers. Bob claims first. After a denied gate opening, withdrawal and second claim, Alice still has a valid ticket, one price remains, sold stays two and withdrawn stays false. Alice then receives exactly the price less gas. No Solidity change was needed.
2. **Inspector errors and account changes.** Why did the address disappear on a failed check-in? Can a correction be made without leaving it visible to another account? The previous submit handler discarded the view. Refresh then treated the same inspector as a new account. We retained the identity and forced the controls to render again. The address remains editable after a validation error during entry. Success, an account or network change, or leaving entry clears it. We avoided persistent browser storage because the address is only needed during one check. The new Node test reproduces this with a simulated wallet and DOM.

### Same tests on both versions

| Suite | v0.2 application | v0.3 application |
|---|---:|---:|
| C++ including partial refund | 10/10 | 10/10 |
| Hardhat including transfer failures | 17/17 | 17/17 |
| Node including inspector correction | 9/10 | 10/10 |
| Six gas readings | 44,484 / 70,111 / 29,874 / 30,840 / 27,408 / 56,892 | Same |

Both runs used the same expanded test files on the same Mac, fresh local Hardhat nodes on loopback port 18545 for C++ (10 ETH per account after setup), separate in-memory Hardhat networks and the same fake wallet configuration. The initial v0.2 release had 9 C++ and 9 Node tests. The extra browser test failed on v0.2 because the input was empty instead of the supplied visitor address. The result improved from 36/37 to 37/37, with no change in Solidity or measured gas. The full wallet walkthrough and screenshots above cover v0.2. The correction was tested automatically and the v0.3 initial organizer screen was checked on a fresh deployment in Brave.

To repeat, use separate clean checkouts for each tag. From the repository root in the v0.2 comparison checkout only, copy the two expanded tests with `git restore --source=v0.3 -- lab4/checks/wallet.test.js lab4/cpp/tickets_test.cpp`. Leave its application files unchanged. In each checkout follow Running, rebuilding C++ after copying the tests. Use a fresh node for each run, one at a time, away from a live demo. The default 8545 works on a free port. For the alternate port change only the URL in the test build copy of `cpp/node.hpp` and use `--port 18545` with the node. Run the Node suite even if comparing a version with an expected failure.

## Gas

[Six receipts, network, revision and fee calculation](docs/gas.md) from `npm run gas`. The run deploys a separate event on an in-memory Hardhat network. The visitor buys one ticket and uses it. The organizer then withdraws the proceeds.

| Method | Change | gasUsed |
|---|---|---:|
| `buyTicket()` | First ticket and sales counter, contract receives ETH | 70,111 |
| `checkIn()` | Existing ticket goes from Valid to Used | 30,840 |
| `withdraw()` | Sets the withdrawal flag and sends ETH | 56,892 |

The first purchase initializes two storage entries. Check-in updates one existing entry. Withdrawal also transfers ETH. The purchase fee was 70,111 × 853,640,272 = 59,849,573,110,192 wei, separate from the ticket price. Reading `price()` via `eth_call` did not create a transaction or charge a network fee.

## Sources

- Solidity documentation (custom errors, events, checks-effects-interactions)
- Hardhat 3 documentation (build, node)
- Ethereum JSON-RPC API specification (`eth_sendTransaction`, `eth_call`, `eth_getTransactionReceipt`)
- libcurl documentation (easy interface)
