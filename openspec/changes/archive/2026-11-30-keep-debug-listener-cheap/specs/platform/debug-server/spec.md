## ADDED Requirements

### Requirement: An idle debug listener does not slow emulation

A run that opens a debug listener with no client attached SHALL execute the same
frames at the same speed as a run without a listener. The per-instruction
precise path and the per-step debug hooks SHALL engage only while a client is
attached.

Attaching SHALL halt the machine before its next step, and detaching SHALL
return the run to its unattached speed without resetting the machine.

#### Scenario: Booting with a listener open matches a plain run

- **WHEN** a disc boots with `--debug-json` open and no client connects
- **THEN** the fields per second match the same boot without the option, and the frame buffer and pixel-tag dumps are byte-identical

#### Scenario: Attaching halts before the next step

- **WHEN** a client connects to a running machine
- **THEN** the machine halts and the client can read registers, step, and resume

#### Scenario: Detaching restores speed

- **WHEN** the last client detaches or its connection drops
- **THEN** the scheduled block path resumes and the field rate returns to the unattached value

#### Scenario: `--precise` is unaffected

- **WHEN** a run is started with `--precise`
- **THEN** it still single-steps from the first instruction, with or without a listener
