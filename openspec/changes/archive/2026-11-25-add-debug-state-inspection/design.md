# Design

## Context

See `proposal.md` and `specs/platform/debug-state/spec.md`. The emulator's
device state is plain data: `Machine` contains `Bus`, `Cpu`, `CodeCache`,
`Gpu`, `Timers`, `Dma`, `Interrupts`, `Spu`, `Cdrom`, `Mdec`, `Sio0`, and their
nested structs by value. The structs also contain host pointers: `Bus.ram`, `Gpu.vram`,
`Spu.ram`, `Mdec.input/output`, `MemoryCard.data`, `Disc.files[].map`,
`Spu.sink`, `Sio0.pad_input`, `FILE*` trace handles, and arena pointers.

v2 has no reflection, no exceptions/RTTI, and arena-based lifetimes. The debug
front-ends from `add-lldb-debug-server` and `add-agent-debug-interface` need one
consistent view, not two hand-written copies. The host targets are 64-bit
little-endian; the schema reports actual widths rather than assuming them.

## Goals / Non-Goals

**Goals:**

- Make every non-pointer field of every subsystem reachable by address and by
  a stable path.
- Keep the view sanitized and read-only so a debugger cannot leak host
  addresses or corrupt device invariants.
- Generate the field schema rather than maintain it by hand.
- Provide field queries, snapshots, and diffs to both front-ends without
  duplicating device reads.
- Add no work to normal emulation.

**Non-Goals:**

- Writing device fields or restoring saved states.
- Exposing host audio queues, window state, or the frontend.
- Implementing the RSP or agent transports.
- Changing any emulated behavior or timing.
- Making the schema ABI stable across code changes; field offsets are
  build-specific, paths are stable.

## Decisions

### One bounded region per subsystem

The debug address space starts at `0xE0000000`, outside the PlayStation map and
the existing `0xF0000000` VRAM/`0xF1000000` SPU regions. Each state block gets a
64 KiB window; `static_assert(sizeof(T) <= 0x10000)` keeps a struct from
crossing into its neighbor.

```text
0xE0000000  machine       64 KiB   scalar machine state; device structs are child views
0xE0010000  bus           64 KiB   mirrors, cache control, region metadata; host pointers excluded
0xE0020000  cpu           64 KiB   architectural and internal CPU/load/delay state; GTE child view
0xE0030000  gpu           64 KiB   draw/display/transfer/scanline state; VRAM is 0xF0000000
0xE0040000  timers        64 KiB   three channels and flags
0xE0050000  dma           64 KiB   seven channels, control, pending/delay state
0xE0060000  interrupts    64 KiB   status, mask, CPU line
0xE0070000  spu           64 KiB   registers, 24 voices, sweep/envelope, noise, transfer, CD audio
0xE0080000  cdrom         64 KiB   bank/command/FIFOs, response queue, timers, sector buffers
0xE0090000  mdec          64 KiB   tables/control/status; input/output are 0xF3000000/0xF4000000
0xE00A0000  sio0          64 KiB   both ports, pad and memory-card protocol state
0xE00B0000  disc          64 KiB   active disc in the CD-ROM: region, title, tracks, file metadata
0xE00C0000  gte           64 KiB   data/control registers and internal MAC state
0xE00D0000  cache         64 KiB   code-cache settings/counters; block storage stays internal

0xF0000000  VRAM          1 MiB
0xF1000000  SPU RAM       512 KiB
0xF2000000  card 0 data   128 KiB
0xF2020000  card 1 data   128 KiB
0xF3000000  MDEC input    256 KiB
0xF4000000  MDEC output   1 MiB
```

The state blocks are not guest memory and are not writable. The large buffers
are exposed by the same read-only state path; guest writes to VRAM/SPU RAM
remain the debug front-ends' existing memory path. The `disc` view points at
`machine->cdrom.disc`, the active disc, not the host `Disc` that `main` loaded.

`machine` does not inline its device structs. Fields such as `machine.bus`,
`machine.cpu`, and `machine.cdrom` are child views that point at the dedicated
blocks; this avoids duplicating every device and keeps the machine block small.
`cpu.gte` likewise points at the GTE block. `cdrom.disc` points at the disc
block. The schema carries a child target for these references.

### Sanitized mirror, not a raw struct copy

A raw `memcpy` of a subsystem would leak host pointers and padding, and would
expose meaningless addresses. Instead, a zeroed mirror is filled field by
field from the live struct:

- every non-pointer scalar and array is copied with a typed load;
- nested structs and arrays are expanded recursively;
- pointer/function-pointer/`FILE*`/`Str`/`FileMap` fields are skipped and stay
  zero;
- child-view fields stay zero in the parent and are read from their own block;
- padding remains zero because the buffer starts zeroed.

The mirror layout matches the target struct's offsets, so a field descriptor's
`offsetof` is the same in the mirror. Reading a byte range that includes an
excluded field returns zero, and the schema says why.

Mirrors are cached in the debug state object and marked dirty by the debug
loop after a step or continue. A read while halted rebuilds only the dirty
subsystems. Nothing is copied while the front-end is not asking for state, so a
normal run pays nothing.

### Region reads are bounded and side-effect-free

`debug_state_read(subsystem, offset, len, dst)` serves bytes from the mirror.
It never calls `gpu_read`, `spu_read`, `cdrom_read`, `timers_read`, or any other
device handler. Reading GPUSTAT, a CD/SPU FIFO count, or a timer counter cannot
consume data, clear flags, or advance time. Out-of-range reads fail instead of
being truncated.

The same rule applies to field queries: they read plain fields and apply pure
decoders. This is the distinction between the state layer and the guest bus:
the bus is for hardware-accurate side effects; the state layer is for
inspection.

### Generate the schema from the Clang AST

C++ has no member reflection. The practical choices are a hand-written getter
list, an X-macro list, or AST code generation. The first two drift. This design
uses a checked-in developer tool, `tools/gen_debug_state.py`:

1. Build a shim translation unit that includes `machine.h` and the device
   headers.
2. Run `clang++ -std=c++23 -I src/v2 -Xclang -ast-dump=json -fsyntax-only`.
3. Parse only record declarations from `src/v2` headers.
4. Emit `src/v2/debug_state_schema.inc`: `StructDesc` and `FieldDesc` arrays
   with names, `offsetof` expressions, `sizeof`/array-count expressions,
   categories, and exclusion reasons.

Offsets and sizes are expressions compiled by the target compiler (MSVC in the
normal build), not numbers computed by clang. The AST supplies names, types,
nesting, and array structure; the generated code remains truthful for the
actual build. Array counts use `sizeof(member)/sizeof(member[0])` in the
generated code when the AST cannot evaluate an enum constant.

The output is committed. The generator has a `--check` mode that regenerates
into a temporary file and diffs it against the committed file; a developer
check (and optional CI job where clang is available) fails when a struct
changes without regeneration. The normal build does not run Python or clang.

Pointers are not guessed at runtime: the generator recognizes pointer,
function-pointer, `FILE*`, `Str`, and `FileMap` types and emits an explicit
exclusion with a reason. A manual annotation table marks the few fields whose
category is `emulator` rather than `guest` (cycle counters, scheduler cursors,
code-cache settings) and supplies decoder keys for status fields. The
alternative, an X-macro per struct, remains the fallback if the AST tool proves
too fragile; the mirror and query APIs are independent of how the table is
produced.

### Field paths and query semantics

Paths use dot and index syntax: `gpu.status`, `timers.channel[0].mode`,
`spu.voice[3].env_level`, `disc.tracks[2].start_lba`,
`memcard.port[0].address`. The parser is a small scanner, not a general
expression language. Queries support:

- subsystem and depth (`fields gpu --depth 1`);
- a specific path (`fields spu.voice[3]`);
- category filters (`--category guest`);
- array expansion limits (`--limit N`) so a 24-voice dump does not explode in
  an agent's context;
- root listing (`state subsystems`).

The core returns structured field/value data through a callback and context
pointer; it does not build JSON. The RSP monitor renders text; the agent renders
JSON. This keeps the core free of transport and formatting concerns.

### Categories and decoding

Every field is one of `guest`, `emulator`, `host`, or `excluded`. Device state
is `guest` by default; cycle counters, scheduler cursors, code generation, and
similar internals are `emulator`; pointers and handles are `excluded` with a
reason. A `--category guest` query is the useful default for agents debugging a
game, while the unfiltered view still satisfies "all fields".

Status-heavy fields get named decoders alongside the raw value:

- `gpu.status`: DMA direction, DMA/VRAM ready, display enable, IRQ, field/scanline bits.
- `timers.channel[].mode`: clock source, reset/IRQ target, overflow, repeat, level, toggle, reached/overflow flags.
- `dma.channel[].chcr`: direction, step, sync mode, start/trigger, and the DPCR/DICR enable/flag bits.
- `spu.control`/`status`, voice `adsr1`/`adsr2`, `env_phase`, pitch and sweep flags.
- `cdrom.stat`/`cause`/`mode`, `sio0.control`/`stat`, `pad.buttons`, `memcard.flag`.

Decoders are pure functions over the raw value. The decoder table is keyed by
path and lives next to the schema. Unknown fields still return their raw value.

### Snapshots and diffs

A snapshot is a compact, versioned capture of every exposed field in schema
order, stored in the debug state arena. It records the schema/build tag and a
subsystem mask. Capturing is passive: it reads the live fields once and does not
run the machine. A full snapshot is bounded (roughly the size of the mirror
plus path indices); the agent owns at most a small number of named snapshots.

`debug_state_diff(a, b)` walks the same schema and reports changed paths with
before/after values; equal fields are omitted. Mismatched schema/build tags
are rejected. This gives an agent a small "what changed after this step/frame"
view without dumping the whole state. The agent front-end stores snapshots and
renders the diff; the state layer owns the capture/compare mechanics.

### Arena ownership and lifetimes

`DebugState` is allocated from the machine's persistent arena. It owns the
per-subsystem mirror buffers (14 x 64 KiB), a bounded snapshot store, and a
dirty mask. The schema table is `static const` in read-only memory. Field
queries and snapshots use a caller-provided writer/callback and never allocate
per field. There are no exceptions or RTTI, and no device code is called from
the state layer.

### Validation

The generated schema and the mirror are library code, so `psx2_test` covers:

- every subsystem's region size and non-overlap (compile-time and table tests);
- schema completeness: every non-pointer field has an entry, every pointer has
  an exclusion;
- path parsing and leaf lookup;
- mirror offsets: the schema offset, the raw struct `offsetof`, and the value
  read from the mirror agree;
- pointer/padding zeroing;
- snapshot round-trip and diff of a changed field;
- no side effects: reading a FIFO-heavy subsystem twice leaves counters and
  positions unchanged.

The generator's `--check` is a developer verification, not a normal build step.
Integration is covered by the two front-end changes once they consume the
layer.

## Risks / Trade-offs

- [The AST generator is fragile or slow] → Keep the shim small, parse only
  project records, commit the generated output, and retain the X-macro fallback.
  The normal build never runs the generator.
- [Offsets change when a struct changes] → Regenerate and compile; paths stay
  stable. The `--check` task catches missing regeneration, and field queries
  report current offsets.
- [A pointer or padding leak slips through] → Zero the mirror, exclude by type
  with a reason, and test that excluded slots read zero. The completeness check
  requires every pointer in the exclusion manifest.
- [Field output is too large for an agent] → Depth, path, category, and array
  limits; snapshots/diffs for bulk work; large buffers are separate regions.
- [The mirror is stale while the machine runs] → Mark dirty on step/continue;
  state queries require a halted target in the front-ends. A read while halted
  rebuilds before serving.
- [A struct exceeds its 64 KiB region] → A static assertion fails the build,
  forcing a deliberate region-size change rather than silent overlap.
- [32-bit host widths or big-endian hosts] → The schema reports actual sizes;
  supported targets are 64-bit little-endian. Cross-endian debugging would need
  a byte-swapping layer and is not a goal.
- [Exposing every field invites writes] → State regions are read-only. Guest
  I/O writes remain available through the bus; curated device-field writes are
  a separate future decision.

## Migration Plan

This change is additive and can land first: it does not depend on the RSP or
agent transports. `add-lldb-debug-server` and `add-agent-debug-interface` then
consume the `DebugState` query/read/snapshot APIs for their field and state
commands. Normal runs are unchanged; rollback removes the new files and the
front-end integration. The schema format starts at version 1; incompatible
metadata changes require a version bump and a regenerated table.

## Open Questions

None. The host audio queue and frontend state are deliberately outside this
capability; they can be added as a separate host summary if needed.
