# Spec Delta

## MODIFIED Requirements

### Requirement: The agent interface is opt-in and local by default

The emulator SHALL NOT expose the agent debug endpoint unless the corresponding
option is supplied. When enabled, it SHALL listen on the requested address and
port, default to `127.0.0.1`, and serve one agent client at a time.

#### Scenario: A normal run exposes no agent endpoint

- **WHEN** psx runs without the agent debug option
- **THEN** no agent debug port is opened

#### Scenario: The agent client connects

- **WHEN** psx runs with the agent debug endpoint enabled
- **THEN** `psx_dbg` can connect and issue commands

#### Scenario: A second agent client is refused

- **WHEN** one agent client is attached and another connects
- **THEN** the second connection is closed and the first session continues

### Requirement: The server announces a ready endpoint

When the agent endpoint is enabled on an ephemeral port, the emulator SHALL
print a machine-readable ready line containing the transport and the actual
port. The line SHALL be emitted after the socket is listening.

#### Scenario: An agent discovers an ephemeral port

- **WHEN** psx starts with the agent endpoint on port zero
- **THEN** its output contains a ready line with the actual listening port before it waits for a client
