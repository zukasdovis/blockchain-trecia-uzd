// SPDX-License-Identifier: MIT
pragma solidity 0.8.28;

import {Tickets} from "../contracts/Tickets.sol";

// Teste gavėjas iš pradžių atmeta ETH, vėliau sutinka juos priimti.
contract TestVisitor {
    bool public accepts;

    receive() external payable {
        require(accepts);
    }

    function buy(Tickets tickets) external payable {
        tickets.buyTicket{value: msg.value}();
    }

    function refund(Tickets tickets, bool acceptPayment) external {
        accepts = acceptPayment;
        tickets.refund();
    }
}

contract TransferFailedTest {
    uint256 constant PRICE = 0.01 ether;
    Tickets tickets;
    TestVisitor visitor;
    bool accepts;

    receive() external payable {
        require(accepts);
    }

    function setUp() public {
        tickets = new Tickets(address(1), PRICE, 3);
        visitor = new TestVisitor();
        tickets.openSales();
        visitor.buy{value: PRICE}(tickets);
    }

    function checkError(bytes memory reason, bytes4 expected) private pure {
        require(reason.length == 4 && bytes4(reason) == expected, "Unexpected error");
    }

    function testRefundCanBeRetriedOnce() public {
        tickets.cancelEvent();
        try visitor.refund(tickets, false) {
            revert("Refund should fail");
        } catch (bytes memory reason) {
            checkError(reason, Tickets.TransferFailed.selector);
        }

        require(tickets.state() == Tickets.EventState.Cancelled);
        require(tickets.tickets(address(visitor)) == Tickets.TicketState.Valid);
        require(tickets.sold() == 1 && address(tickets).balance == PRICE);
        require(address(visitor).balance == 0);

        visitor.refund(tickets, true);
        require(tickets.tickets(address(visitor)) == Tickets.TicketState.Refunded);
        require(address(visitor).balance == PRICE && address(tickets).balance == 0);
        try visitor.refund(tickets, true) {
            revert("Duplicate refund");
        } catch (bytes memory reason) {
            checkError(reason, Tickets.NoValidTicket.selector);
        }
    }

    function testWithdrawalCanBeRetriedOnce() public {
        tickets.openGates();
        tickets.finishEvent();
        uint256 beforePayment = address(this).balance;
        try tickets.withdraw() {
            revert("Withdrawal should fail");
        } catch (bytes memory reason) {
            checkError(reason, Tickets.TransferFailed.selector);
        }

        require(tickets.state() == Tickets.EventState.Finished && !tickets.withdrawn());
        require(tickets.sold() == 1 && address(tickets).balance == PRICE);
        require(address(this).balance == beforePayment);

        accepts = true;
        tickets.withdraw();
        require(tickets.withdrawn() && address(tickets).balance == 0);
        require(address(this).balance == beforePayment + PRICE);
        try tickets.withdraw() {
            revert("Duplicate withdrawal");
        } catch (bytes memory reason) {
            checkError(reason, Tickets.AlreadyWithdrawn.selector);
        }
    }
}
