# Spec Delta

## MODIFIED Requirements

### Requirement: DMA completion raises channel interrupts

When a channel completes, the controller SHALL set that channel's flag in
`DICR` only if the channel mask bit and the `DICR` master enable are both set.
It SHALL recompute the master flag as `bit 15 OR (bit 23 AND any channel flag)`.
Completion and the resulting interrupt request SHALL occur after the transfer's
emulated duration, not within the instruction that starts the transfer.

#### Scenario: Enabled channel sets its flag
- **WHEN** a channel with its mask bit and `DICR` master enable set completes
- **THEN** its `DICR` channel flag is set

#### Scenario: Masked channel does not set its flag
- **WHEN** a channel completes while its mask bit is clear
- **THEN** its `DICR` channel flag remains clear

#### Scenario: Master flag follows flags
- **WHEN** any enabled channel flag is set
- **THEN** `DICR` bit 31 reads one

#### Scenario: Completion waits for the transfer
- **WHEN** software starts a GPU DMA transfer
- **THEN** the channel flag and IRQ3 request appear only after the transfer's emulated duration has elapsed

#### Scenario: Handler return is not preempted
- **WHEN** a DMA transfer is started inside an exception handler
- **THEN** the handler returns to the interrupted context before the transfer's interrupt is delivered
