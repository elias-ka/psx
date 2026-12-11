# platform/debug-state Specification

## Purpose

Provides a shared, read-only, schema-described view of every emulated
subsystem's plain-data state so debug front-ends can inspect any field without
hand-written per-device getters.

## Requirements

### Requirement: Each subsystem has a bounded debug state region

The debug layer SHALL expose one state region per subsystem at a stable address
outside the PlayStation memory map. Region sizes SHALL be compile-time bounded,
and no two regions SHALL overlap.

#### Scenario: Every subsystem has an address

- **WHEN** the region map is queried
- **THEN** CPU, bus, cache, GPU, timers, DMA, interrupts, SPU, CD-ROM, MDEC, SIO0/pad, memory card, disc, GTE, and machine state each have a distinct base address

#### Scenario: Regions do not overlap

- **WHEN** the region map is built
- **THEN** a build-time check rejects overlapping bases or a subsystem larger than its region

#### Scenario: Debug addresses are outside guest memory

- **WHEN** a state region address is compared with the emulated memory map
- **THEN** it does not alias RAM, BIOS, scratchpad, I/O, or the VRAM/SPU debug regions

### Requirement: Every non-pointer field is reachable

The state view SHALL include every plain-data scalar, nested struct, and array
field of every exposed subsystem. Host pointers, function pointers, `FILE*`,
arena pointers, and disc file mappings SHALL be excluded.

#### Scenario: Scalar and array fields are present

- **WHEN** the schema for a subsystem is queried
- **THEN** its scalar fields and fixed-size arrays appear with names, offsets, element sizes, and counts

#### Scenario: Nested structures are reachable

- **WHEN** a nested field such as a timer channel, SPU voice, DMA channel, PD port, or disc track is queried
- **THEN** its own fields are reachable by a path such as `spu.voice[3].pitch_reg`

#### Scenario: Pointer fields are explicitly excluded

- **WHEN** a struct contains a host pointer or file handle
- **THEN** the schema marks that field excluded with a reason and the mirror contains no host address

### Requirement: The state mirror is sanitized

The readable state mirror SHALL be zero-filled before fields are copied. It
SHALL NOT expose host addresses, file handles, function pointers, or padding
bytes that were not written by an emulated field.

#### Scenario: Excluded fields read as zero

- **WHEN** a client reads the storage occupied by an excluded pointer field
- **THEN** the bytes are zero and the schema identifies the field as excluded

#### Scenario: Padding does not leak host data

- **WHEN** a subsystem with alignment padding is mirrored
- **THEN** the padding bytes are zero rather than stale host memory

### Requirement: State regions are read-only

The debug state layer SHALL reject writes to its regions. Guest RAM, BIOS, I/O,
VRAM, SPU RAM, memory-card data, and MDEC buffers SHALL be writable only through
the debug front-ends' memory paths, not through the state layer.

#### Scenario: A write to a state block is rejected

- **WHEN** a client writes to a subsystem state region
- **THEN** the write is rejected and the state is unchanged

#### Scenario: Reads remain repeatable

- **WHEN** a client reads the same state region twice with no execution between reads
- **THEN** both reads return the same bytes

### Requirement: Fields have stable paths and typed metadata

Every exposed field SHALL have a stable path and metadata describing its byte
offset, size, type, array count, and category. Offsets SHALL describe the
running build; paths SHALL be stable across builds.

#### Scenario: A leaf field is queried

- **WHEN** a client requests `spu.voice[3].pitch_reg`
- **THEN** the reply includes the path, offset, type, size, and current value

#### Scenario: A subsystem is listed shallowly

- **WHEN** a client requests the top-level fields of `gpu` with depth one
- **THEN** the reply lists the top-level fields without expanding every nested value

#### Scenario: Offsets match the mirror

- **WHEN** a client reads the bytes at a reported offset
- **THEN** they decode to the value reported for that field

### Requirement: Fields carry a category

Every field SHALL be categorized as `guest`, `emulator`, `host`, or `excluded`.
A query SHALL be able to filter by category.

#### Scenario: Guest state can be isolated

- **WHEN** a client requests fields with the `guest` category
- **THEN** scheduler cursors, code-cache counters, and other emulator internals are omitted

#### Scenario: Excluded fields explain themselves

- **WHEN** a client lists excluded fields
- **THEN** each entry includes a reason such as host pointer, function pointer, or file mapping

### Requirement: Status-heavy fields are decoded

The layer SHALL provide named decoders for status and mode fields, including
GPUSTAT, timer mode, DMA CHCR/DPCR/DICR, SPU control/status/ADSR, CD-ROM
status/cause/mode, SIO0 STAT/CTRL, pad buttons, and memory-card flags.

#### Scenario: GPUSTAT is decoded

- **WHEN** a client requests the GPU status field
- **THEN** the reply includes the raw value and named bits for DMA direction, ready state, display enable, and interrupt state

#### Scenario: Raw values remain available

- **WHEN** a field has a decoder
- **THEN** the raw numeric value is still present alongside the decoded names

### Requirement: State queries have no device side effects

Reading state SHALL copy plain fields and SHALL NOT invoke device read handlers.
Reading GPUSTAT, the CD or SPU FIFOs, or timer registers through the state layer
SHALL NOT consume data, clear flags, or advance any state.

#### Scenario: FIFO reads do not consume

- **WHEN** a client reads the SPU or CD-ROM state through the debug layer
- **THEN** the FIFO counts and read positions are unchanged

#### Scenario: Repeated queries are identical

- **WHEN** a client requests the same subsystem twice with no execution between requests
- **THEN** every field value is identical

### Requirement: Complete snapshots can be produced

The layer SHALL produce a snapshot of selected subsystems containing every
exposed field value in stable order, without changing emulated state. A
snapshot SHALL identify the schema version and the build it came from.

#### Scenario: A subsystem snapshot is complete

- **WHEN** a client snapshots the SPU
- **THEN** the snapshot contains every exposed SPU field, including all voices

#### Scenario: A snapshot is passive

- **WHEN** a snapshot is taken while the machine is halted
- **THEN** the machine state and cycle count are unchanged

### Requirement: Snapshots can be diffed

The layer SHALL compare two snapshots and report changed field paths with their
before and after values. Unchanged fields SHALL be omitted.

#### Scenario: A step produces a small diff

- **WHEN** a snapshot is taken, one instruction is stepped, and a second snapshot is taken
- **THEN** the diff contains the changed CPU, cycle, and device fields and omits unchanged ones

#### Scenario: Diff paths match schema paths

- **WHEN** a diff reports a field
- **THEN** its path is the same path accepted by a field query

### Requirement: Schema completeness is checked

The schema SHALL account for every non-pointer field of every exposed struct.
A check SHALL fail when a struct field is added, removed, or renamed without
regenerating the schema.

#### Scenario: A new field fails the check

- **WHEN** a field is added to a device struct and the schema is not regenerated
- **THEN** the schema check reports the missing field

#### Scenario: Every pointer is excluded

- **WHEN** a struct contains a host pointer or file handle
- **THEN** the exclusion manifest lists it and the completeness check passes

### Requirement: Large buffers are separate regions

VRAM, SPU RAM, memory-card data, and the MDEC input/output buffers SHALL be
exposed as separate debug regions with documented sizes, not inline in a
subsystem state block.

#### Scenario: VRAM is one region

- **WHEN** a client reads the VRAM debug region
- **THEN** it receives exactly the GPU's 1 MiB of video memory

#### Scenario: Both memory cards are reachable

- **WHEN** a client reads the memory-card data regions
- **THEN** each of the two 128 KiB card images is available at its own documented address

### Requirement: The layer does not affect normal runs

The debug state layer SHALL be passive when no debug front-end requests state.
It SHALL NOT add per-instruction work, change device timing, or alter emulated
behavior.

#### Scenario: A normal run is unchanged

- **WHEN** slopstation runs without a debug client
- **THEN** CPU and device behavior matches a run without the debug state layer

#### Scenario: State reads do not advance time

- **WHEN** a client reads state while the machine is halted
- **THEN** the cycle count and every device clock are unchanged
