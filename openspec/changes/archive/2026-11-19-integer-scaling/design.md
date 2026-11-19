# Design

## Context

See `proposal.md` — Why. The constraints that shape the approach:

- `frontend_sdl.cpp` computes a 4:3-corrected output size with
  `display_output_size`, creates a resizable window at `output * scale`, and
  presents with `SDL_RenderTexture(renderer, texture, &src_rect, nullptr)`, which
  stretches the source rectangle across the whole window.
- The window is force-resized to `output * scale` whenever the display area
  changes, overriding whatever the user did with it.
- The renderer is created with `SDL_SetRenderVSync(renderer, 1)` and pacing is
  handled by `frontend_pace`; presentation must not disturb either.
- SDL is version 3.4.20, which provides
  `SDL_SetRenderLogicalPresentation()` and
  `SDL_LOGICAL_PRESENTATION_INTEGER_SCALE`. Its documentation: "the rendered
  content is scaled up by integer multiples to fit the output resolution".
- The reference machine is 2560x1440 at 100% display scaling
  (`SDL_GetDisplayContentScale` reports 1, and the window and drawable are the
  same size), so DPI is not part of the problem being solved. Its usable desktop
  is 2560x1392, so a 320x240 base fits five times.
- The GPU test harness compares VRAM-derived images with `gpu_display_pixel`; it
  never touches the window, so this change cannot affect it. `ps1_docs/gpu/` is
  not involved: this is host presentation, not emulated hardware.

## Goals / Non-Goals

**Goals:**

- Whole-number presentation at any window size, with black letterboxing.
- The 4:3 shape the current code already targets.
- An initial window size that shows the integer behaviour immediately.
- The window belongs to the user after launch.

**Non-Goals:**

- A square-pixel (raw aspect) mode, fullscreen, filters, or shaders.
- High-DPI pixel-density handling, recorded below as a deliberate deferral.
- Any change to the core, the GPU, or the audio path.

## Decisions

### SDL logical presentation instead of a manual destination rect

`SDL_SetRenderLogicalPresentation(renderer, base_width, base_height,
SDL_LOGICAL_PRESENTATION_INTEGER_SCALE)` is set after the renderer is created and
re-issued whenever the base image changes. `SDL_RenderTexture(..., nullptr)` then
fills the logical area rather than the window, and SDL computes the integer
factor, the centring, and the letterbox on every present.

Rationale: SDL already owns the drawable size, the renderer's output scale, and
the resize notification. Computing a destination rect ourselves would duplicate
that and get the rounding wrong at some sizes.

Alternative rejected: computing `dst = {x, y, w, h}` from the window and
`SDL_GetWindowSizeInPixels` by hand. It works, but it has to track resize events,
renderer output changes, and DPI, for no benefit over the built-in mode.

### The base image stays the 4:3-corrected output

`display_output_size` is unchanged: 256x240 becomes 320x240, 512x240 becomes
512x384, 320x240 stays put. Integer scaling applies to that base.

Rationale: a PlayStation framebuffer was shown on a 4:3 television, so 4:3 is
the shape the content was authored for. At the common 320x240 the base is the
native size, so the result is pixel-exact; a 256-wide base is resampled 1.25x
horizontally, which is exact whenever the integer factor is a multiple of four
(1.25 x 4 = 5).

Alternative rejected: scaling the raw framebuffer. It makes every pixel square
but shows 256-wide games at 1.07:1 and 512-wide games at 2.13:1, which is not
what the console looked like.

### Scale zero means auto-fit

`--scale 0` becomes the default: the window opens at
`min(usable_width / base_width, usable_height / base_height)`, clamped to at
least one. `--scale 1..8` still selects an explicit multiple and is reduced to
fit when it would overflow the desktop, which is what the current code already
does for an over-large scale.

Rationale: with the old default of 2 the window is 640x480 on a 1440p desktop,
which invites maximizing — the exact case that used to stretch. Opening at 5x
(1600x1200 here) shows the intended behaviour without a resize.

### No window resize on display-mode change

`frontend_present` drops the `SDL_SetWindowSize` call and only re-issues the
logical presentation when the base size changes.

Rationale: a game switching from 320-wide to 512-wide would otherwise move and
resize a window the user placed. The letterbox absorbs the change, and the
spec now states the window is the user's after launch.

Trade-off: the picture can become physically smaller inside the same window
after a mode change (a 512x384 base inside a 1280x960 window uses a factor of 2
instead of 4). Accepted: the alternative is taking over the window.

### Minimum window size equals the base image

`SDL_SetWindowMinimumSize` is set to the base image size and re-issued with it.

Rationale: below one multiple there is no integer factor, and what SDL does then
is unspecified for our purposes. Refusing the size is simpler than defining a
fallback.

### High-DPI is deferred, not ignored

The window is created without `SDL_WINDOW_HIGH_PIXEL_DENSITY`, so the drawable
is sized in points and a display at 125% or 150% scaling would have Windows
resample the finished frame, softening the integer output. Adding the flag makes
the backbuffer match physical pixels and SDL would then choose the factor in
pixels, which is what we want, but it also changes the units of every size here
(window size in points, drawable in pixels) and cannot be verified on a 100%
display.

Decision: leave it out of this change and record it; it is a one-flag follow-up
with its own verification.

## Risks / Trade-offs

- [A window resized smaller than the base image has no integer factor] →
  minimum window size prevents it; on a base-image change the minimum moves with
  it, which can force the window to grow if the new base is larger. Accepted as
  the lesser evil versus a fractional fallback.
- [The 4:3 base resamples 256-wide horizontally] → the resample is exact at
  factors that are multiples of four; the spec keeps aspect above squareness,
  and the alternative is recorded above.
- [Mode changes shrink the picture inside a fixed window] → documented in the
  spec; the user can resize whenever they want.
- [SDL's integer mode is newer than the rest of the frontend] → it is present in
  the pinned SDL 3.4.20 and its failure is logged and treated as fatal for the
  frontend rather than silently falling back to stretching.
- [The initial auto-fit may produce a very large window on a large monitor] →
  it is clamped to the usable desktop, and an explicit `--scale` always wins.

## Open Questions

- Whether `SDL_LOGICAL_PRESENTATION_INTEGER_SCALE` clips or centres when the
  window is smaller than the logical size cannot be observed once the minimum
  size is enforced; if the minimum is ever relaxed, this needs checking.
- Whether to expose the raw aspect later. Deferred until someone wants it.
