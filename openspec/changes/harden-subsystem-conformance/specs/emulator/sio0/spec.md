# Spec Delta

## ADDED Requirements

### Requirement: Both controller ports are populated independently

The machine SHALL allow each of the two SIO0 ports to hold a controller and a
memory card independently. A port with no device SHALL return `FFh` with no
`/ACK` for every byte of a poll. A device in port 2 SHALL answer when CTRL bit
13 selects that port.

#### Scenario: Controller in port 2

- **WHEN** software selects port 2 and polls address `01h`
- **THEN** the port-2 controller returns `41h`, `5Ah`, and the two button bytes

#### Scenario: Empty port

- **WHEN** software polls a port with no device
- **THEN** every byte returns `FFh`, no `/ACK` is asserted, and the firmware sees a timeout

#### Scenario: Card in port 2

- **WHEN** software selects port 2 and sends address `81h`
- **THEN** the port-2 card asserts `/ACK` and accepts a command byte

#### Scenario: Independent devices

- **WHEN** port 1 holds a controller and port 2 holds a card
- **THEN** a port-1 poll reaches only the controller and a port-2 poll with `81h` reaches only the card
