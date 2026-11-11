# Design

## Context

See `proposal.md` for motivation. Current state that shapes the approach:

- `src/v2/main.cpp` is a CLI loop: `machine_step` forever, polling the BIOS TTY
  hook after every instruction. There is no frame boundary in the executable.
- `Machine` owns VRAM (`u16[1024 * 512]`) allocated from the persistent arena.
  The pointer is stable for the machine's lifetime.
- `psx2_base` has no platform headers. `psx2_test`, `psx2_test_cpu`, and
  `psx2_test_peterlemon` link it and must stay headless.
- SDL3 release-3.4.12 is already vendored through CPM and linked by the v1
  target; the v1 frontend already uses a streaming `RGBA32` texture with
  nearest scaling and vsync.

## Goals / Non-Goals

**Goals:**

- Show the emulator's VRAM in a window, updated once per emulated frame.
- Keep the frontend out of `psx2_base`.
- Preserve the existing headless CLI path.

**Non-Goals:**

- GP1 display-area extraction, rasterizer, vblank, interrupts, audio, input.
- Frame pacing accuracy beyond "one present per `MACHINE_CPU_CYCLES_PER_FRAME`
  steps".
- A debug UI, overlays, or screenshot capture.

## Decisions

### D1 - SDL3 with `SDL_Renderer` and a streaming texture

Use `SDL_Init(SDL_INIT_VIDEO)`, `SDL_CreateWindowAndRenderer`, a
`SDL_TEXTUREACCESS_STREAMING` texture at 1024x512, `SDL_SCALEMODE_NEAREST`, and
`SDL_SetRenderVSync(renderer, 1)`. This is the same pattern v1 uses, so there is
no new integration risk.

Alternatives: GLFW needs a GL context and has no audio/input for later; raw
Win32 + D3D is platform-locked and the repo builds on Linux; raylib is a larger
opinionated framework. SDL3 is already a dependency and covers the later needs
(audio, gamepads) without adding anything.

### D2 - Opaque frontend module, SDL only in its translation unit

`frontend_sdl.h` exposes an opaque `Frontend` and plain functions, and includes
only `base.h`. `frontend_sdl.cpp` includes SDL. `main.cpp` therefore stays
platform-agnostic, and no `psx2_base` source can accidentally depend on SDL.

```
Frontend* frontend_create(Arena* arena, u16 const* vram, u32 scale);
void      frontend_destroy(Frontend* frontend);
bool      frontend_pump(Frontend* frontend);      // false => quit
void      frontend_present(Frontend* frontend);
```

The loop stays in `main.cpp`, so the frontend never needs to know about
`Machine` or the TTY hook.

The `Frontend` struct and the 2 MB RGBA scratch buffer come from the persistent
arena, matching the rest of v2. SDL-owned objects (window, renderer, texture)
are created and destroyed by the module.

### D3 - Whole-VRAM view, converted every frame

Present the entire 1024x512 buffer, not the GP1 display area. This needs no GP1
support, matches what the v1 debug view shows, and makes the PeterLemon
PASS/FAIL pixels (drawn at x=280..320) immediately visible.

Conversion per pixel: bits 0-4 red, 5-9 green, 10-14 blue, bit 15 ignored as the
mask/semi-transparency flag (`ps1_docs/gpu/video-memory-vram.md`). Expand 5 bits
to 8 with `v << 3 | v >> 2` and write an opaque `ARGB8888` word. 1024x512 is
about 2 MB per frame, which is negligible next to the emulation work.

Alternative considered: only reconvert when VRAM changes. That needs dirty
tracking through the GPU, which is not worth it for a debug view.

### D4 - Per-instruction TTY polling stays

The current loop polls `tty_poll_bios` after *every* instruction because the hook
fires only while the CPU is at the BIOS call site. Polling once per frame would
drop output. The windowed loop therefore runs its own step loop:

```
for (i in 0 .. MACHINE_CPU_CYCLES_PER_FRAME) {
    machine_step(machine);
    tty_poll_bios(&tty, &machine->cpu);
}
flush tty;
frontend_present();
```

`machine_run_frame` stays as-is for the tests.

### D5 - Headless mode and explicit failure

`psx2 --headless [bios]` keeps exactly today's loop. Without `--headless`, an
SDL initialization failure prints the SDL error and exits non-zero rather than
silently falling back, so a broken display path is not mistaken for a working
one.

### D6 - Window sizing

Default scale is 2 (2048x1024). The scale is clamped so the window fits the
usable display bounds reported by SDL; `--scale <n>` overrides it. The window is
resizable and the texture scales with it, always nearest-neighbour.

### D7 - Sideload for verification

The only image `psx2` can currently run is the real BIOS, and the BIOS cannot
get past setup without vblank interrupts. To make the frontend verifiable, add
`--exe <path>`, which loads a PS-EXE with the existing `psx_exe_load` from
`test_harness` and runs from its entry point. When `--exe` is given without a
BIOS path, the machine is created with no BIOS, exactly as the PeterLemon runner
does.

Running `psx2 --exe .../CPUADD.exe` then shows that test's PASS pixels in the
window, which exercises the descriptor, texture upload, conversion, and present
path without depending on any GPU work beyond the fill-rect command that already
exists.

## Risks / Trade-offs

- **Timing is approximate.** One instruction is treated as one cycle, so a
  "frame" is a fixed step count. With vsync on, pacing is dominated by the
  display, not the emulator. This is acceptable until vblank timing exists.
- **The view is not the real display.** It shows all of VRAM, including regions
  the hardware would not scan out. That is the point for a debug view, and it
  avoids needing GP1 registers.
- **Large 2 MB conversion.** Cheap, but it does touch memory every frame. If it
  ever matters, a dirty flag in the GPU is the fix.
- **Default window may not fit.** 2048x1024 exceeds some laptop screens; D6
  clamps the scale.
- **Headless and windowed paths diverge.** They share `machine_step` and the TTY
  hook but not the loop. Keeping the windowed loop in `main.cpp` and
  `machine_run_frame` untouched limits the blast radius.

## Open Questions

None blocking.
