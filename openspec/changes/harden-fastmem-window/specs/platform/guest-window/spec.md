# Spec Delta

## MODIFIED Requirements

### Requirement: Window lifetime is per machine

The window SHALL be created for each machine, released before that machine's
arena is destroyed, and SHALL NOT leak views, handles, or reservations across
machine creation and destruction.

#### Scenario: Normal destruction

- **WHEN** a machine with a window is destroyed
- **THEN** its views, section or file handles, and address reservation are released

#### Scenario: Many machines

- **WHEN** a test process creates and destroys many machines
- **THEN** window resources do not accumulate without bound

#### Scenario: Creation failure

- **WHEN** the window cannot be created
- **THEN** the machine still runs with the checked bus path and no window

#### Scenario: Reservation fully released on Windows

- **WHEN** a machine with a window is destroyed on Windows
- **THEN** no part of its address reservation remains reserved after destruction, including placeholder fragments left between mapped views
