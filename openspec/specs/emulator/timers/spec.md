# emulator/timers Specification

## Purpose

Defines the three PlayStation root counters: their memory-mapped registers,
clocking, compare and overflow behavior, flags, and interrupt requests.

## Requirements

### Requirement: Timer registers are memory-mapped

The machine SHALL expose three 16-bit timers at `0x1F801100 + 0x10*N` for
`N=0..2`, with a counter at offset 0, a mode register at offset 4, and a target
register at offset 8. Software reads SHALL return the current register values.

#### Scenario: Counter readback
- **WHEN** software writes a counter value and reads it back
- **THEN** the written value is returned

#### Scenario: Target readback
- **WHEN** software writes a target value and reads it back
- **THEN** the written value is returned

#### Scenario: Mode readback
- **WHEN** software writes a mode value and reads it back
- **THEN** the mode bits are returned together with the current flag bits

### Requirement: Timers count from the system clock

Each timer SHALL increment from its selected clock source: the system clock by
default, Timer1's hblank signal when `EXTC` is set, Timer0's dotclock when
`EXTC` is set, and Timer2's system clock divided by eight when `PSCL` is set.

#### Scenario: Free-run counter advances
- **WHEN** a timer is left free-running in system-clock mode
- **THEN** its counter increases as emulated time advances

#### Scenario: Timer2 prescaler
- **WHEN** Timer2 has the prescaler bit set
- **THEN** its counter advances once for every eight system-clock cycles

#### Scenario: Timer1 hblank source
- **WHEN** Timer1 has `EXTC` set and the GPU completes a scanline
- **THEN** the Timer1 counter advances by one

#### Scenario: Timer0 dotclock source
- **WHEN** Timer0 has `EXTC` set
- **THEN** its counter advances from the GPU dotclock rather than the system clock

### Requirement: Target compare resets or flags the counter

When `ZRET` is set, reaching the target SHALL reset the counter to zero. When
`ZRET` is clear, the counter SHALL continue past the target and wrap at
`0xFFFF`. Reaching the target SHALL set `EQUF`, reaching `0xFFFF` SHALL set
`OVFF`, and reading the mode register SHALL clear both flags.

#### Scenario: Reset on target
- **WHEN** `ZRET` is set and the counter reaches the target
- **THEN** the counter returns to zero

#### Scenario: Free run past target
- **WHEN** `ZRET` is clear and the counter passes the target
- **THEN** the counter keeps counting until `0xFFFF` and wraps

#### Scenario: Flags clear on mode read
- **WHEN** `EQUF` or `OVFF` is set and software reads the mode register
- **THEN** the returned value reports the flag and the flag then clears

### Requirement: Timer interrupts follow the enabled conditions

A timer SHALL request its interrupt source (sources 4, 5, and 6 for timers 0,
1, and 2) when `CMP` or `OVFL` is enabled and the corresponding condition
occurs. One-shot mode SHALL suppress later requests until a mode write;
repeat mode SHALL allow them. Pulse mode SHALL request briefly; toggle mode
SHALL request on the `INTF` one-to-zero transition.

#### Scenario: Target interrupt
- **WHEN** `CMP` is enabled and the counter reaches the target
- **THEN** the timer's `I_STAT` source bit is set

#### Scenario: One-shot suppression
- **WHEN** a one-shot timer has requested an interrupt and reaches the target again
- **THEN** no further request is made until the mode register is written

#### Scenario: Repeat mode
- **WHEN** `REPT` is set and the target is reached repeatedly
- **THEN** each occurrence requests the interrupt again

#### Scenario: Toggle mode
- **WHEN** `LEVL` is set and the `INTF` bit changes from one to zero
- **THEN** the timer requests the interrupt

### Requirement: Mode writes reset the counter and IRQ state

Writing the mode register SHALL reset the counter to zero, clear the compare and
overflow flags, and clear the one-shot state.

#### Scenario: Mode write resets
- **WHEN** software writes the mode register
- **THEN** the counter reads zero and the flags and one-shot state are clear

### Requirement: Machine reset clears timer state

Creating or resetting a machine SHALL clear every timer's counter, mode, target,
and flags.

#### Scenario: Reset values
- **WHEN** a machine is created or reset
- **THEN** all timer registers read zero
