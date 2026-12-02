# Spec Delta

## MODIFIED Requirements

### Requirement: Settings apply live or at the next boot

Settings the running machine depends on SHALL be stored immediately and marked
as requiring a restart; presentation settings SHALL take effect immediately.

#### Scenario: A presentation setting is immediate

- **WHEN** the user toggles fullscreen, window scale, or volume while a game runs
- **THEN** the change is visible without restarting the game

#### Scenario: A boot-time setting waits

- **WHEN** the user changes region, JIT, fastmem, cache, or a memory-card slot while a game runs
- **THEN** the running game is unaffected and the change applies at the next boot
