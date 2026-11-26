# emulator/timers Spec Delta

## MODIFIED Requirements

### Requirement: Mode writes reset the counter and IRQ state

Writing the mode register SHALL latch the mode bits, reset the counter to zero,
clear the compare and overflow flags, clear the one-shot state, and set `INTF`
to one, which is the no-request state. Pulse mode SHALL keep `INTF` at one
except while a request is signalled; toggle mode SHALL invert `INTF` on each
request and request when it changes from one to zero; one-shot mode SHALL leave
`INTF` at zero after its single request.

#### Scenario: Mode write resets

- **WHEN** software writes the mode register
- **THEN** the counter reads zero and the flags and one-shot state are clear

#### Scenario: Pulse mode reads no request

- **WHEN** software writes the mode register and reads `INTF`
- **THEN** `INTF` reads one

#### Scenario: Toggle mode requests on the first compare

- **WHEN** software writes a one-shot toggle mode with the compare interrupt
  enabled and the counter reaches the target
- **THEN** the timer requests source 4 and `INTF` reads zero

#### Scenario: One-shot toggle stops after one request

- **WHEN** a one-shot toggle timer reaches the target again without a new mode
  write
- **THEN** it does not request the interrupt again

## ADDED Requirements

### Requirement: GATF and GATM synchronize the counters

With `GATF` set, timer 0 SHALL take synchronization events from the hblank edge
and timer 1 from the vblank edge. `GATM` value 1 SHALL reset the counter at each
event, and value 3 SHALL pause the counter until the first event and then let it
free-run. Timer 2 with `GATF` set SHALL stop at its current value for `GATM`
values 0 and 3, and SHALL free-run for values 1 and 2.

#### Scenario: Timer 0 resets at hblank

- **WHEN** timer 0 has `GATF=1` and `GATM=1` and the GPU signals hblank
- **THEN** the timer counter restarts from zero

#### Scenario: Timer 1 resets at vblank

- **WHEN** timer 1 has `GATF=1` and `GATM=1` and a field boundary is reached
- **THEN** the timer counter restarts from zero

#### Scenario: Pause until the first event

- **WHEN** timer 0 has `GATF=1` and `GATM=3` before any hblank has occurred
- **THEN** the counter does not advance, and it starts counting after the first
  hblank

#### Scenario: Timer 2 stops

- **WHEN** timer 2 has `GATF=1` and `GATM` is 0 or 3
- **THEN** its counter holds its current value while system cycles elapse

#### Scenario: Timer 2 free-runs

- **WHEN** timer 2 has `GATF=1` and `GATM` is 1 or 2
- **THEN** its counter advances with the system clock
