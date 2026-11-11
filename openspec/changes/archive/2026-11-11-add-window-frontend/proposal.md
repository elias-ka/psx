# Proposal

## Why

The v2 emulator has no way to show what the GPU has drawn. VRAM is written by
the GPU and read only by the PeterLemon PASS/FAIL scan, so there is no way to
see a frame while developing the rasterizer. A window turns every later GPU
change into something observable.

## What Changes

- Link SDL3 into the `psx2` executable only. `psx2_base` stays free of platform
  headers, so the four test executables remain headless.
- Add a `frontend_sdl` module that owns the window, renderer, streaming RGBA32
  texture, nearest-neighbour scaling, vsync, and the event loop.
- Convert the whole 1024x512 VRAM buffer to RGBA after each
  `machine_run_frame` and present it. This is a debug view of VRAM, not the
  GP1-selected display area.
- Add `--headless`, which keeps the current run-forever loop without opening a
  window.
- Add `--scale <n>` for the integer window scale, defaulting to 2.
- Add `--exe <path>` to sideload a PS-EXE, so the window can be verified with the
  existing PeterLemon CPU tests instead of requiring a bootable BIOS.

Out of scope: GP1 display-area extraction, the software rasterizer, vblank and
interrupts, audio, input devices, and any change to emulated hardware behavior.

## Capabilities

### New Capabilities

None. This is host-side tooling; it adds no requirement about the emulated
machine and changes no existing spec. The change sets `skip_specs: true`.

### Modified Capabilities

None.

## Impact

- `src/v2/CMakeLists.txt`: link `SDL3::SDL3` on the `psx2` target.
- `src/v2/main.cpp`: frame loop, argument parsing, `--headless` and `--scale`.
- `src/v2/frontend_sdl.h`, `src/v2/frontend_sdl.cpp`: new frontend module.
- No new dependency: SDL3 release-3.4.12 is already vendored through CPM and
  linked by the v1 target.

VRAM's 1024x512 layout and 5:5:5:1 pixel format are documented in
`ps1_docs/gpu/video-memory-vram.md`; this change only reads that buffer and does
not model any GPU behavior.
