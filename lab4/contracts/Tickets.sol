// SPDX-License-Identifier: MIT
pragma solidity 0.8.28;

/// Vieno renginio bilietai: vienas bilietas adresui, fiksuota kaina wei, ribota talpa.
contract Tickets {
    enum EventState { Created, Sales, Entry, Finished, Cancelled }
    enum TicketState { None, Valid, Used, Refunded }

    address public immutable organizer;
    address public immutable inspector;
    uint256 public immutable price;
    uint256 public immutable capacity;

    // Visi kada nors parduoti bilietai; po grąžinimo nemažinama.
    uint256 public sold;
    EventState public state;
    mapping(address => TicketState) public tickets;
    bool public withdrawn;

    event SalesOpened();
    event TicketBought(address indexed visitor, uint256 price);
    event EventCancelled();
    event Refunded(address indexed visitor, uint256 amount);
    event GatesOpened(uint256 sold);
    event CheckedIn(address indexed visitor);
    event EventFinished();
    event Withdrawn(address indexed organizer, uint256 amount);

    error NotOrganizer();
    error NotInspector();
    error WrongState(EventState current);
    error InvalidInspector();
    error InvalidPrice();
    error InvalidCapacity();
    error StaffCannotBuy();
    error WrongPayment(uint256 expected, uint256 received);
    error SoldOut();
    error AlreadyHasTicket();
    error NoValidTicket();
    error AlreadyWithdrawn();
    error TransferFailed();

    modifier onlyOrganizer() {
        if (msg.sender != organizer) revert NotOrganizer();
        _;
    }

    modifier onlyInspector() {
        if (msg.sender != inspector) revert NotInspector();
        _;
    }

    modifier inState(EventState expected) {
        if (state != expected) revert WrongState(state);
        _;
    }

    constructor(address inspector_, uint256 price_, uint256 capacity_) {
        // Kontrolierius turi būti atskiras žmogus, kitaip organizatorius pats sau žymėtų bilietus.
        if (inspector_ == address(0) || inspector_ == msg.sender) revert InvalidInspector();
        if (price_ == 0) revert InvalidPrice();
        if (capacity_ == 0) revert InvalidCapacity();
        organizer = msg.sender;
        inspector = inspector_;
        price = price_;
        capacity = capacity_;
    }

    function openSales() external onlyOrganizer inState(EventState.Created) {
        state = EventState.Sales;
        emit SalesOpened();
    }

    function buyTicket() external payable inState(EventState.Sales) {
        // Darbuotojai nepirkinėja: taip kontrolierius negali įsileisti pats savęs, o organizatorius - mokėti sau.
        if (msg.sender == organizer || msg.sender == inspector) revert StaffCannotBuy();
        if (msg.value != price) revert WrongPayment(price, msg.value);
        if (sold >= capacity) revert SoldOut();
        if (tickets[msg.sender] != TicketState.None) revert AlreadyHasTicket();
        tickets[msg.sender] = TicketState.Valid;
        sold += 1;
        emit TicketBought(msg.sender, msg.value);
    }

    function cancelEvent() external onlyOrganizer {
        if (state != EventState.Created && state != EventState.Sales) revert WrongState(state);
        state = EventState.Cancelled;
        emit EventCancelled();
    }

    function refund() external inState(EventState.Cancelled) {
        if (tickets[msg.sender] != TicketState.Valid) revert NoValidTicket();
        // Pirma pažymime grąžinimą, tik tada siunčiame ETH: pakartotinis kvietimas jau ras Refunded.
        tickets[msg.sender] = TicketState.Refunded;
        emit Refunded(msg.sender, price);
        _send(msg.sender, price);
    }

    function openGates() external onlyOrganizer inState(EventState.Sales) {
        state = EventState.Entry;
        emit GatesOpened(sold);
    }

    function checkIn(address visitor) external onlyInspector inState(EventState.Entry) {
        if (tickets[visitor] != TicketState.Valid) revert NoValidTicket();
        tickets[visitor] = TicketState.Used;
        emit CheckedIn(visitor);
    }

    function finishEvent() external onlyOrganizer inState(EventState.Entry) {
        state = EventState.Finished;
        emit EventFinished();
    }

    function withdraw() external onlyOrganizer inState(EventState.Finished) {
        if (withdrawn) revert AlreadyWithdrawn();
        // Finished ir Cancelled nesuderinami, todėl pajamos niekada nesutampa su grąžinimais.
        uint256 amount = sold * price;
        withdrawn = true;
        emit Withdrawn(organizer, amount);
        _send(organizer, amount);
    }

    function _send(address to, uint256 amount) private {
        (bool ok, ) = payable(to).call{value: amount}("");
        // Nepavykus pervedimui atšaukiamas visas kvietimas kartu su apskaitos pakeitimu.
        if (!ok) revert TransferFailed();
    }
}
