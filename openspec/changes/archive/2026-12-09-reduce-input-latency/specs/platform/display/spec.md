# Spec Delta

## ADDED Requirements

### Requirement: Presentation sync can be turned off

The host SHALL present with vsync by default. The host SHALL offer a
presentation setting that disables vsync so a presented frame does not wait
for the display refresh; with sync disabled the picture may tear.

#### Scenario: Default presentation waits for refresh

- **WHEN** no sync setting has been chosen and a frame is presented
- **THEN** presentation waits for the display refresh as before

#### Scenario: Sync off presents without the refresh wait

- **WHEN** presentation sync is disabled in settings and a frame is presented
- **THEN** the frame is presented immediately without waiting for the refresh

#### Scenario: Sync re-enabled

- **WHEN** presentation sync is turned back on
- **THEN** presenting waits for the display refresh again
