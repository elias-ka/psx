## ADDED Requirements

### Requirement: Timer advancement is batched exactly

Advancing a timer by an interval SHALL produce the same counter, `EQUF`,
`OVFF`, `INTF`, and interrupt-line state as advancing it one tick at a time
over that interval, whatever the interval length.

The implementation SHALL NOT call the per-tick path when neither the compare
target nor the overflow point can be reached inside the interval.

#### Scenario: A free-running channel skips the tick walk
- **WHEN** a channel's counter is 100, its target is 40000, and it is advanced by 32 ticks
- **THEN** the counter becomes 132 with no flag changes, without 32 per-tick steps

#### Scenario: Compare inside the window still walks
- **WHEN** a channel's counter is 100, its target is 110, and it is advanced by 32 ticks
- **THEN** `EQUF` is set and, with `ZRET`, the counter is reset exactly as the per-tick path would

#### Scenario: Overflow inside the window still walks
- **WHEN** a channel's counter is `0xFFF0` and it is advanced by 32 ticks
- **THEN** `OVFF` is set and the counter wraps exactly as the per-tick path would

#### Scenario: An interval longer than the counter range is unchanged
- **WHEN** a channel is advanced by `0x10000` ticks or more
- **THEN** every wrap and flag transition still occurs

#### Scenario: A target equal to the counter does not match immediately
- **WHEN** a channel's counter equals its target and it is advanced by a short interval
- **THEN** no compare flag is raised, because the counter must pass the target again
