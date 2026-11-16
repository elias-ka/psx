# Proposal

## Why

`src/v2` has accumulated dead abstractions and a few oversized functions that
mix unrelated jobs. The clearest example is the per-frame layer: `Machine`
stores a `frame_scratch` arena, but nothing ever allocates from it, and both
`machine_frame_begin()` and `machine_run_frame()` are unreachable because every
entry point steps manually to poll the BIOS TTY hook. The runners also pass
their work arena as `frame_scratch`, so the one code path that would clear it
would free test image data mid-run.

At the same time, reviewing the interpreter and rasterizer is harder than it
needs to be: instruction handlers re-extract operands inline, `gp1_write()`
mixes GPUREAD state with ten commands, and the test runner `main()`s carry
argument parsing, execution, image comparison, and reporting in one body.

## What Changes

- Remove the dead per-frame layer: `Machine::frame_scratch`, the
  `frame_scratch` parameter of `machine_create()`, `machine_frame_begin()`,
  and `machine_run_frame()`. **BREAKING** (internal API only): every
  `machine_create()` call site drops one argument.
- Stop runners from passing their work arena as a machine-owned arena; each
  runner keeps a single scratch arena with one clear owner.
- Make CPU instruction handlers readable by decoding operand fields once into
  a small struct instead of re-extracting them at every use. Dispatch tables
  and behavior stay unchanged.
- Split functions that mix concerns: `gp1_write()` into readback and command
  handlers, `draw_triangle()` into vertex ordering and span emission, and the
  three test-runner `main()`s into per-entry run helpers.
- Remove dead code and stale references: `manifest_validate()`,
  `Gpu::upper_vram`, the no-op texture-alias path
  (`TextureInfo::aliased` / `sample_texel_ordered()`), single-line aliases,
  and the stale `openspec/changes/bus-fastmem` comment in `bus.h`.
- Tighten interfaces and includes: move `raster.h` out of `gpu.h`, forward
  declare `Machine` in `test_harness.h`, make `tty_putc()` and
  `dma_channel_enabled()` internal, and add missing direct includes.
- Replace `std::vector`/`std::string` in `peterlemon_runner.cpp` with the
  arena/fixed-array pattern used by `cpu_test_runner.cpp`.
- Hoist duplicated helpers: `path_dir()` (three runners), `width_mask()`
  (DMA and interrupts), `expand5()` (GPU and rasterizer).

Explicitly out of scope:

- No hardware or observable behavior changes. GPU rendering, bus mapping, DMA
  sequencing, timer sources, and CPU semantics are preserved; existing
  `ps1_docs/` citations in moved code remain authoritative.
- No new emulated hardware, no new test ROMs, no frontend feature work.
- Foundation library surface used by tests (`str_compare`, `str_hash`,
  `align_down`, etc.) is left alone.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/machine`: removes the "Frame scratch resets every frame"
  requirement and the frame-scratch wording from machine ownership, creation,
  and reset. The remaining requirements (persistent state, power-on reset,
  devices do not allocate) are unchanged.

## Impact

- `src/v2/machine.h`, `src/v2/machine.cpp`
- `src/v2/main.cpp`, `src/v2/cpu_test_runner.cpp`,
  `src/v2/gpu_test_runner.cpp`, `src/v2/peterlemon_runner.cpp`
- `src/v2/cpu.h`, `src/v2/cpu.cpp`
- `src/v2/gpu.h`, `src/v2/gpu.cpp`, `src/v2/raster.cpp`
- `src/v2/dma.h`, `src/v2/dma.cpp`, `src/v2/bus.h`, `src/v2/tty.h`,
  `src/v2/tty.cpp`, `src/v2/test_harness.h`, `src/v2/test_harness.cpp`
- `openspec/specs/emulator/machine/spec.md` (through a change delta). The
  spec Purpose line also mentions frame-scratch arenas, but OpenSpec preserves
  established purposes during archive, so that one-line edit is recorded as an
  archive-time follow-up in `design.md`.

Validation: `psx2_test` (foundation), PeterLemon CPU manifest, and the GPU
image manifest. No expected output changes.
