# Spec Delta

## MODIFIED Requirements

### Requirement: The debug server is opt-in and local by default

The emulator SHALL NOT open a debug socket unless a debug-server option is
supplied. When enabled, it SHALL listen on the requested TCP address and port,
defaulting to `127.0.0.1`, and SHALL serve at most one client at a time.

#### Scenario: A normal run opens no debug socket

- **WHEN** psx runs without a debug-server option
- **THEN** no debug TCP port is opened

#### Scenario: An enabled server accepts a client

- **WHEN** psx runs with the debug server enabled on a port
- **THEN** an LLDB or GDB client can connect to that port

#### Scenario: A second client does not disturb the first

- **WHEN** one client is already attached and another connection arrives
- **THEN** the second connection is closed and the first session continues

### Requirement: The client can start halted or stop at program entry

With the wait option, the server SHALL halt before the first instruction until
a client connects. With the entry option, the server SHALL stop at the loaded
PS-EXE or disc boot entry after sideload.

#### Scenario: Wait mode starts at power-on

- **WHEN** psx starts with the wait option and no client has connected
- **THEN** no guest instruction has executed

#### Scenario: Entry mode stops at the loaded program

- **WHEN** a PS-EXE or disc boot executable is loaded and the entry option is enabled
- **THEN** the machine stops at the executable's entry address before its first instruction
