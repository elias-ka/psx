# Proposal

## Why

The debugger must expose every register and field, not just the CPU and a
handful of decoded summaries. Hand-writing getters for the CPU, bus, code
cache, GPU, timers, DMA, interrupts, SPU, CD-ROM, MDEC, SIO0, pad, memory card,
and disc would drift as soon as a struct changes and would still miss fields. This change
adds a shared debug state layer: sanitized read-only state regions, a generated
field schema, and query/snapshot data that both debug front-ends consume.

## What Changes

- Add a debug-only state region map outside the PlayStation address space: one
  bounded block per subsystem, plus large buffers for VRAM, SPU RAM,
  memory-card data, and the MDEC input/output buffers.
- Add a sanitized read-only mirror for every subsystem. All non-pointer scalar
  fields, nested structs, and arrays are exposed; host pointers, function
  pointers, `FILE*`, arena pointers, and disc file mappings are excluded; padding
  is zeroed so a dump cannot leak host addresses.
- Add a generated field schema with stable paths, byte offsets, type and array
  widths, field categories (`guest`, `emulator`, `host`), and enum/bitfield
  decode metadata. The schema generator is a checked-in developer tool; the
  generated table is compiled against the real structs so offsets come from the
  target compiler.
- Add a field query API: `fields <path>` with depth, subsystem, and category
  filters; per-subsystem state snapshots; and snapshot/diff data that the
  front-ends render. Queries read live state without invoking device read
  handlers, so they have no side effects.
- Add curated decoders for the status-heavy fields: GPUSTAT, timer mode,
  DMA CHCR/DPCR/DICR, SPU control/status/ADSR/envelope, CD-ROM status/cause/mode,
  SIO0 STAT/CTRL, pad buttons, and memory-card flags.
- Explicitly out of scope: writes to the raw state blocks; save/restore states;
  any change to emulated behavior or timing; host window/audio-queue state;
  the RSP and agent transports (separate changes); v1 emulator changes; BIOS HLE.

## Capabilities

### New Capabilities

- `platform/debug-state`: shared, read-only, schema-described inspection of all
  emulated subsystem state.

### Modified Capabilities

- None. This change exposes state; it does not change how the machine emulates
  any device.

## Impact

- New `src/v2/debug_state.{h,cpp}`, a generated `src/v2/debug_state_schema.inc`,
  and `tools/gen_debug_state.py`; `src/v2/CMakeLists.txt` adds the new source.
  The generated table uses `offsetof` and `sizeof` compiled by the target
  compiler, and static assertions keep every subsystem block within its region.
- `add-lldb-debug-server` and `add-agent-debug-interface` consume this layer for
  `monitor fields`, `fields`, `state --subsystem`, `snapshot`, and `diff`. They
  no longer read device fields directly for those views.
- Hardware references: `ps1_docs/system/iomap.md`,
  `ps1_docs/cpu/cpuspecifications.md`, `ps1_docs/gpu/status-register.md`,
  `ps1_docs/system/timers.md`, `ps1_docs/spu/soundprocessingunitspu.md`,
  `ps1_docs/cdr/`, `ps1_docs/cpu/mdec/`, and `ps1_docs/sio/`.
- No emulated behavior, timing, or file-format change. The state layer is
  active only when a debug front-end asks for it.
