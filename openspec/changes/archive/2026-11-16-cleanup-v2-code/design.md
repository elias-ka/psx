# Design

## Context

See `proposal.md` — Why. The relevant current state:

- `Machine` stores `frame_scratch`, but no code allocates from it. The only
  clear is in `machine_frame_begin()`, and its only caller is
  `machine_run_frame()`, which no binary calls.
- `main.cpp` and all three test runners step manually because they must call
  `tty_poll_bios()` after every instruction. `gpu_test_runner.cpp` passes its
  work arena as `frame_scratch` and then allocates decoded images from it.
- `cpu.cpp` handlers take a raw instruction word and re-extract `rs/rt/rd/sa`
  at every use. Dispatch tables are already data-driven.
- `gpu_test_runner.cpp:main`, `cpu_test_runner.cpp:main`, `raster.cpp:draw_triangle`,
  and `gpu.cpp:gp1_write` each mix two or more independent jobs.
- `peterlemon_runner.cpp` uses `std::vector`/`std::string`, against the v2
  arena/fixed-storage convention.

The refactor is behavior-preserving: no emulated instruction, bus mapping, DMA
sequence, timer source, or rasterization rule changes, so existing
`ps1_docs/` citations stay valid. Timing and accuracy assumptions are unchanged.

## Goals / Non-Goals

**Goals:**

- One clear owner for every arena and one reason for every clear.
- Handlers and helpers whose argument names are visible at the call site.
- Remove code that cannot execute or cannot change an observable result.
- Keep hot-path allocation at zero.

**Non-Goals:**

- Change any emulator output, test expectation, or `ps1_docs/` behavior.
- Build a vectorized rasterizer or fast-path span writer.
- Remove foundation library surface that tests use (`str_hash`,
  `align_down`, `str_span`) or public bus capability setters
  (`bus_set_ram_mirror`, `bus_set_bios_mirror`) that represent hardware the
  emulator may grow into.
- Touch `src/common/`, `src/core/`, or `ps1_docs/`.

## Decisions

### 1. Delete the machine frame layer instead of wiring it up

Remove `Machine::frame_scratch`, the second `machine_create()` parameter,
`machine_frame_begin()`, and `machine_run_frame()`.

- Memory: the persistent arena keeps every long-lived allocation; each runner
  keeps its own scratch arena (4–16 MiB, already the case). No lifetime
  changes for machine state.
- The GPU's `frame_ready` flag remains the presentation boundary; `main.cpp`
  keeps its `step → tty_poll_bios → check frame_ready` loop.
- Alternatives considered:
  - Wire `main.cpp` through `machine_run_frame()` with a per-step callback.
    Rejected: adds an indirection and a callback parameter to serve one
    caller's TTY polling, and no other binary can use it.
  - Keep both functions as a convenience API. Rejected: the scratch arena
    would stay unowned and the clear would remain a landmine for callers that
    alias their work arena.
- Spec: the `emulator/machine` delta removes "Frame scratch resets every
  frame". The spec Purpose still says "persistent and frame-scratch arenas";
  OpenSpec preserves established purposes during archive, so that single line
  is updated directly in `openspec/specs/emulator/machine/spec.md` when the
  change is synced/archived. It is not part of the delta.

### 2. Decode CPU operands once per instruction

Add a small plain struct and pass it by value through the existing dispatch
tables:

```cpp
struct InstFields {
    u32 rs;
    u32 rt;
    u32 rd;
    u32 sa;
    u32 imm;    // raw 16-bit immediate
    u32 target; // raw 26-bit jump target
    u32 funct;  // low 6 bits: SPECIAL function or COP0 function
};

using CpuOp = void (*)(Cpu* cpu, Bus* bus, InstFields f);
```

`execute()` decodes once, and handlers read `f.rt`, `f.rd`, and cached
register values. Signed immediates go through `imm_se(f)` so each handler
states its own interpretation.

- Rationale: removes repeated `field_*(inst)` extraction, makes operand roles
  obvious at the call site, and keeps the data-driven table shape.
- Cost: a 20-byte struct instead of a 4-byte word per dispatch. v2 is a
  high-level emulator validated by test ROMs, not a cycle-accuracy target; if
  this ever shows up in a profile it is a local change back to a word.
- Alternatives: locals inside each handler (keeps repeated extraction and adds
  three lines per handler); decoded state stored in `Cpu` (mutable
  cross-call state that complicates reset and debugging).
- Exception, branch-delay, and load-delay state machines are untouched; only
  operand access changes. The `SPECIAL`, `REGIMM`, and `PRIMARY` tables keep
  their shape.

### 3. Split mixed functions along their existing seams

- `gp1_write()` → `gp1_read_info()` for GP1(10h..1Fh) and
  `gp1_write_command()` for the command switch.
- `draw_triangle()` → `sort_vertices()` for the y/x ordering and
  `draw_span()` for the per-scanline emission. The four `write_span_*` call
  sites get a `SpanParams` value (colors, deltas, u/v, flags, x/y) instead of
  ~15 positional arguments.
- Runner `main()`s → `run_entry()`/`run_test()` helpers returning a small
  status enum; `main()` keeps argument parsing and summary reporting.
- `main.cpp:main` → `load_bios()` and `load_exe()` helpers.
- `machine_step()` → `raise_timer_interrupts()` and `sync_gpu_irq()` helpers,
  leaving the step order visible in one short function.

Each split moves code without changing evaluation order, so behavior is
preserved by construction.

### 4. Dead code and no-op paths

- `TextureInfo::aliased`, `sample_texel_ordered()`, and
  `texture_overlaps_dest()` are removed. Both sampling branches call the same
  function, so the flag currently changes nothing. If a vectorized span fast
  path is added later, it must reintroduce an overlap guard at that point.
- Remove `manifest_validate()` (unused), `Gpu::upper_vram` (written, never
  read), `gpu_soft_reset()` (one-line alias), and the stale
  `openspec/changes/bus-fastmem` comment in `bus.h`.
- Make `tty_putc()` and `dma_channel_enabled()` `static`; both are used only
  in their own translation unit.

### 5. Includes, interfaces, and shared helpers

- `gpu.h` stops including `raster.h`; `gpu.cpp` includes it directly. No
  `gpu.h` consumer names a raster type.
- `test_harness.h` forward-declares `Machine` instead of including
  `machine.h`; `test_harness.cpp`, `cpu_test_runner.cpp`, and other users
  include what they name.
- Add direct includes for symbols currently reached transitively
  (`<cstdlib>` in `test_base.cpp`, `<cstring>` in `test_harness.cpp`).
- Hoist `path_dir()` into `test_harness.h/.cpp`, `width_mask()` into
  `base.h`, and 15-bit color expansion into a new `src/v2/color.h` used by
  `gpu.cpp`, `raster.cpp`, and `gpu_test_runner.cpp`. `color.h` also takes
  `color_15()` from `gpu.cpp` so packing and expansion stay together.
- Replace `peterlemon_runner.cpp`'s `std::vector`/`std::string` with a fixed
  `PeterEntry` array (same cap style as `HARNESS_MANIFEST_ENTRIES`) and
  `Str` selections in the persistent arena. Storage source: persistent arena,
  matching the other runners; no per-test allocation.

## Risks / Trade-offs

- [Silent operand decode drift] → Convert handlers mechanically, one table at
  a time, and run the PeterLemon manifest after each table. A handler that
  needs `imm` vs `imm_se` must show that at the use site.
- [Lost intent behind the aliased-texture guard] → Record the reason in the
  design and keep the span writer's per-pixel order; a future fast path must
  reinstate the guard. Current output is identical because both branches call
  the same sampler.
- [Large diff obscures review] → One task per concern (frames, CPU, GPU/raster,
  runners, includes/dead code), each independently buildable.
- [`machine_create()` signature break] → Four call sites; compile errors are
  exhaustive. No external API exists.
- [Stale spec Purpose after archive] → Explicit archive-time edit recorded in
  `tasks.md`.
- [Struct passing cost] → Not a correctness risk; revert to a word if profiling
  ever asks for it.
