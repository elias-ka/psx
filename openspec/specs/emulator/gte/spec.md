# emulator/gte Specification

## Purpose

Defines the PlayStation Geometry Transformation Engine (COP2): its data and
control register files, the COP2 transfer and branch instructions that access
them, the coordinate/general/color command set, and the saturation and division
results software observes.

## Requirements

### Requirement: COP2 accesses the GTE register files

The CPU SHALL expose the GTE data registers (COP2 registers 0-31) and control
registers (COP2 registers 32-63) through MFC2, MTC2, CFC2, CTC2, LWC2, and SWC2.
MFC2 and CFC2 SHALL use the one-instruction coprocessor load delay, and CU2 SHALL
gate every access.

#### Scenario: Data register round-trip
- **WHEN** software writes a vector, color, FIFO, MAC, or LZCS register and reads it back
- **THEN** the value matches the documented packing and sign extension

#### Scenario: Control register round-trip
- **WHEN** software writes a matrix, translation, background/far color, projection, or depth-cue control register and reads it back
- **THEN** the value matches the documented 16-bit or 32-bit storage width

#### Scenario: Coprocessor load delay
- **WHEN** an instruction immediately after MFC2 or CFC2 reads the destination register
- **THEN** it observes the register's value from before the move

#### Scenario: Disabled COP2
- **WHEN** software accesses COP2 while CU2 is clear
- **THEN** the CPU raises a coprocessor-unusable exception

### Requirement: GTE register reads and writes follow the documented storage

Reads SHALL sign-extend the documented 16-bit data and control registers, and
writes SHALL truncate into the documented storage width. SXY0-SXY2 and SZ0-SZ3
SHALL behave as FIFOs, SXYP SHALL mirror SXY2 while moving the FIFO on write, and
IRGB/ORGB SHALL convert between 5-bit and 8-bit color forms.

#### Scenario: SXYP write moves the FIFO
- **WHEN** software writes SXYP
- **THEN** SXY0 receives the previous SXY1, SXY1 receives the previous SXY2, and SXY2 receives the written value

#### Scenario: IRGB and ORGB conversion
- **WHEN** software writes IRGB or reads IRGB/ORGB
- **THEN** IR1-IR3 are expanded by 0x80 on write and collapsed with saturation to 0..31 on read

### Requirement: GTE coordinate commands transform vertices

The GTE SHALL implement RTPS, RTPT, NCLIP, AVSZ3, and AVSZ4. RTPS and RTPT SHALL
apply the rotation matrix and translation, shift by `sf`, saturate MAC/IR/SZ as
documented, divide H by SZ3 with the UNR reciprocal algorithm, write the screen
X/Y and depth-cue results, and push the SXY and SZ FIFOs. NCLIP SHALL compute the
signed clipping area. AVSZ3 and AVSZ4 SHALL scale the sum of the last three or
four SZ values and write OTZ.

#### Scenario: Single perspective transform
- **WHEN** RTPS executes with a valid vertex, rotation matrix, translation, H, and screen offset
- **THEN** IR1-IR3, MAC1-MAC3, SZ3, SXY2, MAC0, and IR0 contain the documented results

#### Scenario: Triple perspective transform
- **WHEN** RTPT executes
- **THEN** it processes V0, V1, and V2 in order, shifts the SXY/SZ FIFOs for each vertex, and applies the depth-cue result on the last vertex

#### Scenario: Divide overflow
- **WHEN** H is not less than twice SZ3, including SZ3 equal to zero
- **THEN** the divide result saturates to 0x1FFFF and FLAG bits 17 and 31 are set

#### Scenario: Normal clipping
- **WHEN** NCLIP executes with three screen coordinates
- **THEN** MAC0 contains the signed area of the triangle in the documented clockwise/anticlockwise sense

#### Scenario: Average Z
- **WHEN** AVSZ3 or AVSZ4 executes
- **THEN** MAC0 contains the scaled sum and OTZ contains the saturated result

### Requirement: GTE general-purpose commands calculate vectors

The GTE SHALL implement MVMVA, SQR, and OP. MVMVA SHALL select the rotation,
light, or color matrix; V0, V1, V2, or IR; and TR, BK, FC, or no translation, and
SHALL reproduce the documented far-color and reserved-matrix behavior. SQR SHALL
square IR1-IR3. OP SHALL compute the documented cross product using the rotation
matrix diagonal.

#### Scenario: Matrix-vector multiply
- **WHEN** MVMVA executes with each supported matrix, vector, and translation combination
- **THEN** MAC1-MAC3 and IR1-IR3 contain the documented results

#### Scenario: Far-color translation
- **WHEN** MVMVA selects FC as the translation vector
- **THEN** the result matches the hardware's reduced formula and the overflow flags match the full operation

#### Scenario: Square
- **WHEN** SQR executes with `sf` clear or set
- **THEN** MAC1-MAC3 contain the shifted squares and IR1-IR3 contain the saturated results

#### Scenario: Cross product
- **WHEN** OP executes
- **THEN** MAC1-MAC3 contain the cross product of IR and the rotation-matrix diagonal (RT11, RT22, RT33), and IR1-IR3 contain the clamped results

### Requirement: GTE color commands calculate and queue colors

The GTE SHALL implement NCS, NCT, NCCS, NCCT, NCDS, NCDT, CC, CDP, DCPL, DPCS,
DPCT, INTPL, GPF, and GPL. Color commands SHALL apply the light matrix, color
matrix, primary color, far color, depth-cue interpolation, and general-purpose
interpolation as documented, write the saturated 8-bit color FIFO, and update
IR1-IR3. Triple commands SHALL repeat for V0, V1, and V2; DPCT SHALL repeat three
times using RGB0.

#### Scenario: Normal color single
- **WHEN** NCS executes
- **THEN** the color FIFO receives the saturated MAC/16 result and IR1-IR3 contain the clamped color-matrix result

#### Scenario: Normal color triple
- **WHEN** NCT or NCCT executes
- **THEN** each of V0, V1, and V2 produces one color FIFO entry in order

#### Scenario: Depth cue
- **WHEN** NCDS, CDP, DCPL, DPCS, DPCT, or INTPL executes
- **THEN** the result includes the far-color and IR0 interpolation terms and the color FIFO contains the saturated result

#### Scenario: General-purpose interpolation
- **WHEN** GPF or GPL executes
- **THEN** the color FIFO receives the scaled/interpolated result and IR1-IR3 are updated

### Requirement: GTE flags report saturation and overflow

The GTE SHALL reset FLAG at the start of each command and set the documented MAC0,
MAC1-MAC3, IR, color, SZ, divide, and SXY saturation bits. Bit 31 SHALL be the OR
of the error bits on read. Software writes to FLAG SHALL be masked to
`0x7FFFF000`.

#### Scenario: MAC overflow flags
- **WHEN** a command produces a MAC result outside the signed 44-bit range
- **THEN** the corresponding positive or negative MAC flag is set

#### Scenario: IR saturation flags
- **WHEN** a command clamps IR1-IR3, IR0, SXY, SZ, or a color component
- **THEN** the matching FLAG bit is set

#### Scenario: FLAG readback
- **WHEN** software reads FLAG
- **THEN** bit 31 reflects the error bits and writes to bits 0-11 and 31 are ignored

### Requirement: COP2 commands and branches decode correctly

COP2 command instructions SHALL latch `sf`, `lm`, `mx`, `v`, and `cv` from the
instruction and dispatch on the low six opcode bits. BC2F SHALL always branch and
BC2T SHALL never branch, with the delay slot executed either way.

#### Scenario: Command dispatch
- **WHEN** software issues a COP2 command
- **THEN** the engine executes the command selected by the real opcode bits, independent of the fake opcode bits

#### Scenario: Coprocessor branch
- **WHEN** software executes BC2F or BC2T
- **THEN** BC2F transfers control to the target, BC2T does not, and both execute their delay slot
