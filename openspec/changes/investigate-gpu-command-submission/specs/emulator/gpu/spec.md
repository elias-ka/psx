# Spec Delta

## MODIFIED Requirements

### Requirement: GPU status reads report ready state

The GPU SHALL return the documented reset value from its status register. GPUSTAT
bit 26 (IDLE) SHALL report whether the GPU can accept the next command word, bit
28 (WFEP) SHALL report whether the GP0 write FIFO is empty, and bit 25 (DREQ)
SHALL follow the GP1(04) DMA direction. The ready bits SHALL be asserted after
reset and SHALL return to ready after the GPU consumes the last queued command
word.

#### Scenario: GPUSTAT after reset
- **WHEN** the status register is read after reset
- **THEN** the documented reset value is returned with the command-receive and DMA-ready bits asserted

#### Scenario: Queued command completion
- **WHEN** command words are queued and the GPU consumes the last one
- **THEN** IDLE and WFEP report ready again

#### Scenario: DREQ follows DMA direction
- **WHEN** `GP1(04)` selects a DMA direction
- **THEN** GPUSTAT bit 25 reports that direction's documented request state
