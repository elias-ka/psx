# Spec Delta

## ADDED Requirements

### Requirement: A Europe console starts the game in PAL mode

When a game starts on a machine whose console region is Europe, the GPU SHALL
enter PAL mode with the same state a `GP1(08)` write with bit 3 set produces:
PAL scanline timing, 314-line non-interlaced fields, and GPUSTAT bits 17-22
reflecting the PAL display mode. A later `GP1(08)` write SHALL replace that
mode.

#### Scenario: PAL field after startup

- **WHEN** a game starts on a Europe machine
- **THEN** from the next field boundary each field spans 314 lines and each line takes 2167.5 CPU cycles

#### Scenario: GPUSTAT reports the PAL mode

- **WHEN** software reads GPUSTAT after a game starts on a Europe machine
- **THEN** bits 17-22 report the PAL display mode selected by bit 3

#### Scenario: The game selects NTSC

- **WHEN** the game writes `GP1(08)` with bit 3 clear
- **THEN** subsequent fields span 263 lines and lines take 2152.5 CPU cycles
