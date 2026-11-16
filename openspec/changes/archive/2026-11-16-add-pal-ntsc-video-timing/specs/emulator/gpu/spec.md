# Spec Delta

## ADDED Requirements

### Requirement: GPU scanline clock follows the PAL line timing

The GPU SHALL advance one scanline per 2167.5 CPU cycles of emulated time while
PAL video mode is selected, using the PAL console clock.

#### Scenario: PAL line period
- **WHEN** PAL mode is selected and 2167.5 CPU cycles of emulated time elapse
- **THEN** the GPU scanline counter advances by one

#### Scenario: Mode change applies to subsequent scanlines
- **WHEN** `GP1(0x08)` changes the video mode while a field is running
- **THEN** later scanlines use the line period of the new mode no later than the next scanline

### Requirement: PAL field length follows the interlace mode

The GPU SHALL use 314 lines for a non-interlaced PAL field and SHALL alternate
313- and 312-line fields when 480i interlace is enabled.

#### Scenario: Non-interlaced PAL field length
- **WHEN** PAL mode has interlace disabled
- **THEN** every field is 314 lines

#### Scenario: Interlaced PAL field alternation
- **WHEN** PAL mode has interlace enabled
- **THEN** the long and short fields alternate between 313 and 312 lines

#### Scenario: PAL field wrap marks a frame boundary
- **WHEN** a 314-line PAL field reaches its last line
- **THEN** the scanline counter wraps to line zero and the field completes

### Requirement: PAL vertical range produces VBlank and IRQ0

The GPU SHALL treat a PAL field as in VBlank from `Y2` through `Y1` and SHALL
signal one IRQ0 when the scanline reaches `Y2`, including when `Y2` exceeds the
NTSC field length.

#### Scenario: PAL fullscreen VBlank window
- **WHEN** `Y1` is `0x13` and `Y2` is `0x133` in a 314-line PAL field
- **THEN** lines `0x133` through `313` and `0x00` through `0x12` are VBlank

#### Scenario: PAL IRQ0 at Y2
- **WHEN** the scanline reaches `Y2` in a PAL field
- **THEN** interrupt source 0 is requested and `I_STAT` bit 0 is set

#### Scenario: PAL Y2 beyond the NTSC field length
- **WHEN** PAL mode is selected and `Y2` is `0x133`
- **THEN** IRQ0 is still requested at line `0x133` instead of being suppressed

### Requirement: Frontend paces presentation to the emulated field duration

The interactive frontend SHALL delay consecutive frames toward the duration of
the completed emulated field, so monitor refresh is not the only rate control.
Headless runs and test runners SHALL run unpaced.

#### Scenario: PAL pacing
- **WHEN** a 314-line PAL field completes on a faster display
- **THEN** frames are presented at approximately 49.8 per second

#### Scenario: NTSC pacing
- **WHEN** a 263-line NTSC field completes on a faster display
- **THEN** frames are presented at approximately 59.8 per second

#### Scenario: Presentation overruns the field duration
- **WHEN** presenting a frame takes longer than the emulated field duration
- **THEN** the frontend presents the next frame without adding an extra delay

#### Scenario: Headless run is unpaced
- **WHEN** the machine runs without a frontend
- **THEN** frame boundaries do not introduce wall-clock delays
