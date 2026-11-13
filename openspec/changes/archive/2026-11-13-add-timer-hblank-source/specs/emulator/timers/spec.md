# Spec Delta

## MODIFIED Requirements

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
