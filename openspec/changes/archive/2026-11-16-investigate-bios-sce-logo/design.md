# Design

## Context

See `proposal.md` - Why. The current state is already narrowed by the archived
palette investigations and by a live comparison with psxe using the same
`SCPH1001.BIN`.

Observed in `psx2` while the SCE splash is on screen:

- The gray background is correct: the top buffer is filled with `0x5AD6`, which
  matches the psxe reference (181,181,181 after 5:5:5 expansion). The background is
  not white and is not the color bug.
- The SONY quad is submitted as `GP0 0x2C` with CLUT `0x780C`, texture page
  `0x000D`, and destination `(200,68)-(440,92)`. CLUT `0x780C` resolves to VRAM
  `(192,480)`, which holds the gold ramp (`0x0016`, `0x0015`, ...) at draw time.
  The blue variant (`CLUT 0x7800`, page `0x000A`) is also present in the Gs
  primitive pool but is not the visible one.
- The BIOS uses two 640x240 buffers at VRAM `y=0` and `y=240`. The live GPU state
  toggles `display_start_y` between `1` and `241`; the top buffer contains the
  gray background and the logo, the bottom buffer remains black. The frontend
  presents whatever `display_start_y` points at when `frame_ready` is set.
- The orange diamond occupies `x=226..412, y=113..239` in the visible buffer and
  is clipped at the 240-line drawing area. The full diamond, the lower triangle
  pair, and `COMPUTER ENTERTAINMENT` are absent. The frame is static for several
  seconds while the shell state sits at 50, then it moves to state 25
  (system-controller/BIOS probe) and the display remains black.
- The TTY prints `VSync: timeout (293:292)` once. The kernel VSync loop reads
  `GPUSTAT` (`0x1F801814`) and Timer1 (`0x1F801110`); the frame counter at
  `0x80079D9C` still advances.
- `MACHINE_CPU_CYCLES_PER_STEP` is `3` in `src/v2/machine.h`. Every instruction
  advances the GPU and timers by 3 cycles, while the shell's tight waits are close
  to 1 cycle per instruction on hardware.
- The BIOS contains real GTE code (`RTPS`/`RTPT` at `0x8004E3B4` and nearby), and
  `src/v2/cpu.cpp` `op_cop2` only moves registers. PC sampling during the splash
  showed the hot path in libgpu (`0x8004Fxxx`), not the GTE range, so GTE use by
  the splash is unproven.

Reference material:

- `ps1_docs/gpu/status-register.md` - GPUSTAT bit 31/bit 13 field behavior,
  VBlank timing.
- `ps1_docs/gpu/display-control-commands-gp1.md` - display start/area and
  VBlank range.
- `ps1_docs/gpu/timings.md` - NTSC line and field timing.
- `ps1_docs/gpu/render-polygon-commands.md` and
  `ps1_docs/gpu/rendering-attributes.md` - textured quads, CLUT, tpage, quad
  split.
- `ps1_docs/system/timers.md` - Timer1 hblank clock.
- `ps1_docs/system/interrupts.md` - VBlank IRQ and I_STAT delivery.

## Goals / Non-Goals

**Goals:**

- Decide, with evidence, whether each visible symptom is a GPU/rasterizer issue,
  a timing/IRQ issue, or a boot/shell gating issue.
- Produce a minimal fix direction for each confirmed cause, with the affected v2
  subsystem and a verification method.
- Keep the investigation deterministic and reproducible from a trace, not from
  one-off observations.
- Keep the CPU/GPU ratio, display presentation, and boot gating decisions
  separate so a fix in one does not mask a bug in another.

**Non-Goals:**

- Implementing the fix in this change.
- Building a BIOS boot path, HLE BIOS, kernel scheduler, or CD command/IRQ
  protocol.
- Reworking the rasterizer unless the trace shows a primitive is built correctly
  but drawn incorrectly.
- Adding a GTE implementation unless the trace proves the splash executes it.
- Treating the reference emulator as authoritative for undocumented behavior;
  `ps1_docs/` and the BIOS-visible command sequence decide.

## Decisions

### Trace from the GPU boundary outward

Reuse the pattern from the archived SCE investigations: env-gated
(`PSX2_TRACE_INTRO`), read-only instrumentation that logs, per emulated field:

1. `display_start_x/y`, display H/V start/end, draw area, draw offset, `tpage`,
   and `GPUSTAT`;
2. GP0 `E1`..`E6` draw-state writes and CPU-to-VRAM uploads (destination,
   dimensions, and the first/last words);
3. `0x2C`/`0x2D`/`0x38`/`0x30` primitives with their vertex/UV/CLUT words;
4. CLUT contents at `(192,480)`, `(256,480)`, and `(320,480)` whenever they
   change;
5. VBlank IRQ, GPUSTAT bit 31 edges, Timer1 count, and the kernel frame counter;
6. the shell state words (`0x80066940`, `0x80066948`) and the PC.

Rationale: the palette and wordmark facts are known; the missing evidence is the
ordering between the gold palette write, the wordmark draw, the display swap, and
the field counter. A single field-indexed trace can distinguish all three
hypotheses.

Alternative considered: instrument only the GPU and skip the shell state.
Rejected because the screen stops updating while the shell is in state 25; without
the state word the trace cannot tell a GPU bug from a stalled boot state.

### Separate timing from rendering in the decision gates

The trace must answer four yes/no questions:

1. Is the blue palette current when the wordmark is drawn? If not, the fix is in
   phase/cycle timing, not in the color path.
2. Is the bottom buffer ever filled with the gray background? If not, the fix is
   in the frame/buffer loop or the boot gating, not in `gpu_display_pixel`.
3. Are the lower diamond triangles submitted, and are they clipped only by the
   draw area? If submitted but clipped, the fix is the splash position/offset; if
   never submitted, the fix is the splash phase or boot state.
4. Does the shell remain in state 25 because a device response is missing? If so,
   record the limitation under the project's stop rule instead of expanding into
   BIOS/CD internals.

This prevents a local patch (for example, forcing a blue CLUT) from hiding a
timing or boot-state failure.

### Measure cycle accounting before changing the GPU

`MACHINE_CPU_CYCLES_PER_STEP = 3` is a coarse constant. On the shell's simple
instruction stream it makes the GPU/timers run roughly 3x faster per instruction
than hardware. The kernel VSync timeout budget and the palette/wordmark ordering
are both sensitive to this ratio. The investigation will measure:

- the number of CPU instructions between consecutive VBlank edges;
- the Timer1 delta returned by the kernel VSync routine;
- the field count between the blue ramp, the gold ramp, and the wordmark draw;
- whether a 1-cycle/instruction experiment (without changing the GPU timing
  model) moves the wordmark draw ahead of the gold recolor.

Alternative considered: jump directly to per-instruction cycle costs. Rejected as
the first step because it changes every test ROM's timing; a measured ratio first
shows whether the constant is actually the cause.

### Snapshot presentation, but do not use it to hide missing content

`src/v2/frontend_sdl.cpp` presents at `gpu.frame_ready` (field boundary) and reads
the live display start/area. If the shell swaps `display_start_y` during VBlank,
the frontend can show the black back buffer. The investigation will record the
display start at field start and compare it with the value at presentation. A
separate presentation snapshot is a candidate fix, but it is not a substitute for
the missing bottom-buffer content; both will be reported separately.

### Stop rule for boot-state work

If the shell's state 25 depends on CD/mechacon or kernel scheduling state, stop
and record the limitation. The SCE splash is allowed to remain a documented,
bounded limitation if the remaining gap is BIOS-internal. A follow-up change is
only proposed for the parts that can be fixed from the GPU/timing/presentation
side.

## Findings

The `PSX2_TRACE_INTRO` field trace was run against `roms/SCPH1001.BIN` in
windowed and headless modes. Fields are counted at the GPU field boundary; the
windowed trace for the splash is reproducible in three runs for the palette,
wordmark, diamond, and background events.

### Field and buffer sequence

- The shell sets `GP1(08) = 0x000003` at field 102: 640x240, 15bpp, NTSC, no
  interlace. `GP1(07)` is `(16,255)` (239 visible lines) and `GP1(06)` gives a
  640-pixel display width.
- `display_start_y` alternates `(0,1)` and `(0,241)` every field. The draw area
  alternates `(0,1,639,240)` / `(0,241,639,480)` and the draw offset alternates
  `(0,1)` / `(0,241)`. This is the two-buffer frame loop.
- The top buffer receives the gray fade and the top half of the logo; the bottom
  buffer receives black clears and the same top half shifted by the 241 offset.
  The bottom half of the logo is outside the 240-line draw area in both buffers.

### Background flash

- `op=28` full-screen flat quads are submitted every field with the fade color.
  The top buffer's color rises from `0x0421` to `0x5AD6` between fields 166 and
  222. The bottom buffer's sampled color stays `0x0000` for the entire trace.
- The bottom-buffer fade quad has vertices starting at `(0,241)` and the active
  draw offset is `(0,241)`, so it is displaced to `482..722` and clipped by the
  241..480 draw area. The top-buffer fade quad starts at `(0,1)` with offset
  `(0,1)`, so it lands at `2..242` and is visible.
- The gray `0x5AD6` is correct and matches the reference. The flashing is the
  display start alternating between the gray top buffer and the black bottom
  buffer, not a color-conversion error.

### Wordmark palette ordering

- CLUT base 192 holds the blue ramp at field 145
  (`4e51 41ab 3968 3525 2480 2ce2 45cc 5693 45ee 3104 3d89 4a2f 28c1 56b5`)
  and the gold ramp at field 223 (`0016 0015 ...`).
- The first `0x2C` wordmark quad is submitted at field 272 with `CLUT=0x780C`,
  `tpage=0x000D`, and destination `(200,68)-(440,92)`. The bottom wordmark quad
  at `(200,397)-(440,427)` uses `CLUT=0x7810` and is clipped by the 240-line
  draw area.
- No wordmark quad is drawn while the blue ramp is current. The red SONY text is
  the gold CLUT being sampled at field 272; the color path is behaving as
  written. The remaining problem is the order/timing of the wordmark draw versus
  the palette upload, not the CLUT decode.

### Diamond primitives

- The diamond is submitted, not missing. At field 222 the trace contains one
  `0x38` Gouraud quad with vertices
  `(192,240)`, `(320,112)`, `(320,368)`, `(448,240)` and two `0x30` Gouraud
  triangles with vertices
  `(446,240)`, `(320,114)`, `(320,366)` and
  `(194,240)`, `(320,114)`, `(320,366)`.
- The two mirrored triangles are both present. The visible shape is their top
  half: the top-buffer draw area is `1..240` with offset `1`, so the vertices
  `112..368` are clipped at 240. The bottom-buffer draw with offset 241 maps the
  same vertices to `353..609`, which is also clipped to `353..480` (screen
  `112..239`).
- The diamond is 256 pixels tall and centered at `y=240`; the display mode is
  640x240. The lower half cannot be visible with the current mode/draw area. This
  is either a 480-like logo layout being shown on a 240-line mode, or a wrong
  vertex/offset contract. The rasterizer's quad split is not the cause.

### Boot state and VSync timeout

- The shell state is 50 from field 7 through field 393, then becomes 25 at field
  394. `I_MASK` changes from `0x0009` to `0x000D` (the CDROM bit) at the same
  transition.
- The frame counter advances by one per field except field 393, where the delta
  is 0. The windowed run prints `VSync: timeout (293:292)` at field 395.
- With the current 3-cycles-per-instruction step, the trace shows 188,702-188,703
  instructions per field and a Timer1 delta of 263. With a temporary 1-cycle
  step, the trace shows 566,107-566,108 instructions per field and the same
  Timer1 delta, but the splash never reaches the `0x2C`/`0x38` draw by field 555;
  the shell remains in state 50. The GPU manifest (18/18) and PeterLemon manifest
  (29/29) still pass with 1 cycle. A constant 3-to-1 change is therefore not a
  safe fix; the boot path is sensitive to the CPU/GPU ratio.

### GTE and reference caveats

- The BIOS contains `RTPS`/`RTPT` code around `0x8004E3A0`, but PC sampling during
  the splash shows no execution in `0x8004D000-0x8004E000`; the hot path is
  libgpu at `0x8004Fxxx`. The diamond is submitted through libgpu, so the missing
  GTE is not the explanation for the visible half-diamond.
- psxe's 320x240 window shows the whole 1024x512 VRAM scaled down, because its
  frontend uses the 1024x512 texture as the display buffer. That is why it shows
  the full diamond and bottom text; it is a layout/color reference, not a 1:1
  composition of the 640x240 field. The exact display composition must be
  decided from the mode/field trace and `ps1_docs/`.

## Fix Direction

- Do not patch the CLUT values or the quad/triangle split. The wordmark palette
  is a phase/order bug and the diamond triangles are present.
- First decide the intended display composition for the SCE splash. The mode is
  640x240, but the logo is laid out over a 480-like vertical range and the
  diamond is 256 pixels tall. Resolve whether the splash is a 240-line image
  with wrong vertices/offset or a 480-line image being shown in 240p; that choice
  determines the fix for both the diamond clipping and the bottom buffer.
- Then replace the constant 3-cycles-per-instruction step with a per-instruction
  cycle model (or a calibrated equivalent) and re-run the same field trace. The
  1-cycle experiment is not the fix; it changes the boot path. This is the
  likely direction for the late wordmark draw and the missing VBlank at field
  393.
- Trace and fix the full-screen fade's draw-offset contract. The bottom-buffer
  `op=28` quad uses absolute `y=241` vertices with a 241 draw offset and is
  double-offset; it must be resolved in the Gs/draw-state path, not by a
  special-case in the rasterizer.
- Snapshot the display start/area for presentation so the frontend does not show
  a buffer mid-swap. This is necessary for the flashing but does not replace the
  missing bottom-field fade.
- Apply the stop rule to the state 25 / CDROM transition: progressing past the
  splash needs BIOS CD/mechacon or kernel behavior and remains out of scope
  unless the user explicitly asks for a BIOS boot path.

## Follow-up Scope

A follow-up implementation change should cover:

- The display composition decision and any 240-line versus 480-line layout fix
  for the SCE splash.
- Per-instruction cycle accounting in `src/v2/cpu.cpp` / `src/v2/machine.*`,
  validated against the PeterLemon and GPU manifests and the field trace.
- The full-screen fade draw-offset contract, without special-casing the intro.
- Display-start/area snapshotting in `src/v2/frontend_sdl.cpp` for consistent
  presentation.

It should not include CD/mechacon emulation, kernel scheduling, HLE BIOS, or a
BIOS boot path. The `PSX2_TRACE_INTRO` instrumentation used for this
investigation has been removed; the findings in this document are the durable
output of the change.

## Risks / Trade-offs

- **Instrumentation perturbs timing** -> keep samples read-only, gate with an
  environment variable, and use emulated field/instruction counts for ordering,
  not wall time. Remove the trace before archiving.
- **Sampling misses short-lived GP0 commands** -> copy the whole GPU state and
  the Gs primitive pool in one read per field; repeat the trace across runs.
- **Cycle-accounting changes regress the test ROMs** -> land any change behind a
  measured comparison and rerun the PeterLemon and GPU manifests.
- **The splash may intentionally use a gold phase in the BIOS** -> compare the
  full field sequence with psxe and the documented sequence before declaring a
  bug.
- **The shell is a rabbit hole** -> apply the stop rule; the deliverable is a
  supported fix direction, not a BIOS reimplementation.
- **The reference emulator is not authoritative** -> use it to locate differences,
  then confirm the intended behavior from the BIOS command sequence and
  `ps1_docs/`.

## Migration Plan

No data or code migration. The change produces investigation notes and a fix
direction. Temporary trace code is removed before the change is archived; any
follow-up implementation gets its own change.

## Open Questions

- The exact display composition of the SCE splash: is it a 240-line image with
  wrong vertices/offset, or a 480-line image being displayed in 240p? The mode
  trace says 640x240, but the logo occupies a 480-like vertical range and the
  diamond is 256 pixels tall. This decision gates the clipping and bottom-buffer
  fixes.
- The correct per-instruction cycle model. The 1-cycle experiment shows the boot
  path is sensitive to the CPU/GPU ratio, but it does not prove the hardware
  ratio or the right per-opcode costs.
- Whether the user wants the boot path to progress past the SCE logo (requiring
  device responses) or only wants the splash frame to render correctly. This
  affects the follow-up scope, not the investigation.
