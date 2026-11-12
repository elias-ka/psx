# Spec Delta

## ADDED Requirements

### Requirement: GPU scanline clock follows NTSC line timing

The GPU SHALL advance one scanline per 2152.5 CPU cycles of emulated time while
the machine is running.

#### Scenario: Scanline advances after one line period
- **WHEN** 2152.5 CPU cycles of emulated time elapse
- **THEN** the GPU scanline counter advances by one

#### Scenario: A full non-interlaced field wraps
- **WHEN** a 240p field reaches 263 scanlines
- **THEN** the scanline counter wraps to line zero and the field completes

### Requirement: NTSC field length follows the interlace mode

The GPU SHALL use 263 lines for a non-interlaced NTSC field and SHALL alternate
263- and 262-line fields when 480i interlace is enabled.

#### Scenario: Non-interlaced field length
- **WHEN** interlace is disabled
- **THEN** every field is 263 lines

#### Scenario: Interlaced field alternation
- **WHEN** interlace is enabled
- **THEN** the long and short fields alternate between 263 and 262 lines

### Requirement: VBlank spans Y2 to Y1

The GPU SHALL consider the field to be in VBlank from the scanline equal to
`Y2` through the scanline before `Y1`, wrapping across the field boundary.

#### Scenario: Default NTSC VBlank window
- **WHEN** `Y1` is `0x10` and `Y2` is `0x100` in a 263-line field
- **THEN** lines `0x100` through `0x102` and `0x00` through `0x0F` are VBlank

#### Scenario: Mid-field range change
- **WHEN** `Y2` is changed to a later scanline in the same field
- **THEN** the new VBlank start is used when the scanline reaches it

### Requirement: VBlank requests IRQ0 once per field

The GPU SHALL signal one VBlank request when the scanline reaches `Y2`. The
machine SHALL deliver that request as interrupt source 0. The request SHALL
occur once per field and SHALL NOT repeat for the rest of the same VBlank.

#### Scenario: IRQ0 at the vertical display end
- **WHEN** the scanline reaches `Y2`
- **THEN** interrupt source 0 is requested and `I_STAT` bit 0 is set

#### Scenario: VBlank with the display disabled
- **WHEN** the display is disabled and the scanline reaches `Y2`
- **THEN** interrupt source 0 is still requested

### Requirement: Out-of-range Y2 suppresses VBlank IRQ0

The GPU SHALL NOT request IRQ0 when `Y2` is outside the current field length.

#### Scenario: Y2 past the last scanline
- **WHEN** `Y2` is greater than or equal to the current field length
- **THEN** no VBlank request is generated for that field

### Requirement: GPUSTAT bit 31 follows the scanline field state

The GPU SHALL report GPUSTAT bit 31 from the field state: zero during VBlank,
alternating per displayed scanline in 240p, and set only during the long
field's displayed lines in 480i.

#### Scenario: 240p field bit
- **WHEN** consecutive displayed lines are scanned in 240p
- **THEN** GPUSTAT bit 31 alternates between zero and one

#### Scenario: 240p VBlank bit
- **WHEN** the scanline is in VBlank in 240p
- **THEN** GPUSTAT bit 31 reads zero

#### Scenario: 480i long and short fields
- **WHEN** the long field is in its displayed lines and the short field is active
- **THEN** bit 31 reads one in the long field's display and zero in the short field

### Requirement: GPUSTAT bit 13 reports the v2 field value

The GPU SHALL report GPUSTAT bit 13 as one after reset in 240p and SHALL report
the current field value in 480i, using one for the long field and zero for the
short field.

#### Scenario: 240p reset value
- **WHEN** the GPU is reset into 240p
- **THEN** GPUSTAT bit 13 reads one

#### Scenario: 480i field values
- **WHEN** 480i interlace is active
- **THEN** bit 13 reads one during the long field and zero during the short field

### Requirement: Field updates preserve other GPUSTAT bits

Updating the field/scanline bits SHALL NOT change the draw-state, DMA,
display-enable, or GPU IRQ bits of GPUSTAT.

#### Scenario: Draw and DMA bits survive a field update
- **WHEN** the scanline crosses VBlank and GPUSTAT bit 31/13 change
- **THEN** the other GPUSTAT bits retain their previous values

### Requirement: GP1 reset restores display timing defaults

A GP1 soft reset SHALL restore `Y1=0x10`, `Y2=0x100`, 256x240 NTSC mode, and
display off, and SHALL restart the field clock at the beginning of a field.

#### Scenario: Reset restarts VBlank timing
- **WHEN** GP1(00) is written after changing the display range
- **THEN** subsequent VBlank requests use the default range and the restarted field clock

### Requirement: Timing register writes apply at the next boundary

Writes to `GP1(07)` and `GP1(08)` SHALL take effect at the next scanline or
field boundary. Exact historical mid-frame transition behavior is not required
by this change.

#### Scenario: New vertical range takes effect
- **WHEN** `Y2` is written while a field is running
- **THEN** the new VBlank start applies no later than the next scanline

#### Scenario: New interlace mode takes effect
- **WHEN** the interlace bit is changed
- **THEN** the next field uses the corresponding field-length behavior
