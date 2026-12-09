# Design

## Context

See proposal.md for motivation. Current state in `src/app/frontend_sdl.cpp`:
the window is created at `output * scale`, SDL logical presentation scales the
picture at whole-number multiples, the window minimum is the current base
image, and `frontend_set_scale` (called on every live-settings apply) resizes
the window to the stored scale. The base image itself comes from
`display_output_size()` and stays as is. SDL is confined to
`frontend_sdl.cpp`; `frontend_sdl.h` must not gain a platform-layer dependency,
so window geometry crosses that boundary as a plain value struct.

## Goals / Non-Goals

**Goals:**

- Window size and position are user state: persisted, restored, and never
  rewritten by unrelated settings changes or display-mode changes.
- The picture is fitted into the window by the presenter, at a whole-number
  multiple whenever one fits.
- Keep the change inside the frontend, app shell, and settings code; the
  emulator core and frame capture are untouched.

**Non-Goals:**

- Fractional smooth scaling modes, shaders, or texture filtering changes.
- Changing the 4:3 base-image correction or the emulated display area.
- Rescaling shell text when the window is resized after startup (the font
  scale is still chosen once at startup from the opening window height).

## Decisions

### The presenter computes the destination rect

`frontend_present` drops `SDL_SetRenderLogicalPresentation` entirely. Each
present it queries `SDL_GetRenderOutputSize` (render-output pixels, so HiDPI
is handled by SDL's own coordinate space) and computes the destination rect
from the current base image (`output_width/height`):

- `scale = min(out_w / base_w, out_h / base_h)` with integer division. If
  `scale >= 1`, the rect is `base * scale`, centered; leftover area is the
  existing black clear.
- If `scale == 0` (window smaller than the base image), the rect is the
  largest fractional fit preserving the base aspect, centered, clamped to at
  least 1x1.

The texture source rect is unchanged (the captured display area), so the
texture is still stretched from display area to base aspect exactly as the
logical presentation did. The shell pass no longer toggles logical
presentation off and on; ImGui already renders in window coordinates.

Alternative considered: keep logical presentation and only persist geometry.
Rejected: the minimum-size coupling and the per-frame shell toggle remain,
and a base-image change still rewrites logical size and minimum size.

### frontend owns a geometry cache; main syncs it into settings

`frontend_sdl.h` gains a plain struct:

```cpp
struct FrontendWindowPlacement {
    bool has_geometry = false;
    s32 x = 0, y = 0;
    u32 width = 0, height = 0;
};
```

The `Frontend` struct caches the last windowed placement, seeded from the
actual window after creation. `frontend_wait` refreshes it on
`SDL_EVENT_WINDOW_RESIZED` / `SDL_EVENT_WINDOW_MOVED` (event data carries the
new logical coordinates), skipping updates while the window is fullscreen,
minimized, or maximized so those sizes never become the remembered windowed
geometry. `frontend_set_scale` also refreshes the cache after resizing.
`frontend_window_geometry(frontend, out)` returns a copy of the cache.

`main.cpp` polls that copy once per loop (and once on the exit path): when it
differs from `Options`, the geometry fields are updated, the saved-options
snapshot is synced, and the existing coalesced-save path persists it. No new
callbacks or threads; the cache lives in the arena-owned `Frontend` and the
placement struct is a by-value copy with no allocation.

### Initial placement resolution happens in frontend_create

`frontend_create` takes the scale, whether the scale was explicitly requested
for this run, and the saved placement (or none). Resolution order:

1. Saved geometry present and scale not explicitly requested: reuse its size,
   clamped to the usable bounds of the display it intersects. If the saved
   rect intersects no display's usable bounds, keep the clamped size and
   center on the primary display.
2. Otherwise the existing scale policy against the 320x240 placeholder base:
   explicit scale, or 2 by default, reduced to the largest whole multiple
   that fits the primary usable bounds; scale 0 means that fitted multiple.

The window is created with `SDL_CreateWindowWithProperties` (title, width,
height, x/y or centered, resizable) followed by
`SDL_CreateRendererWithProperties`, both verified present in the bundled SDL3
headers, replacing `SDL_CreateWindowAndRenderer`. The minimum size is then a
constant 320x240 via `SDL_SetWindowMinimumSize`, set once, never updated.

### Scale becomes a one-shot request

- `Options` gains `window_x/y/width/height`, `window_geometry_set`, and
  `scale_set`. `--scale` parsing sets `scale_set`; `psx.ini` `scale=` does
  not, so saved geometry outranks a stored scale but not the command line.
- `app_apply_live_settings` no longer calls `frontend_set_scale`.
- The Settings > Video scale combo becomes a Window Size dropdown (like the
  Region row, but display-only state seeded from the startup scale) whose
  selection sets a new `UiCommand::window_scale_request` (0 = fit, 1..8). Applying
  commands calls `frontend_set_scale` once for that request.
  `frontend_set_scale` itself is unchanged in behavior (resize to N times the
  *current* base image, reduced to fit the primary usable bounds) and shares
  the fit calculation with window creation.
- `psx.ini` stops writing `scale=` and writes `window_x/y/width/height` when
  geometry is set. Parsing still accepts `scale=` (legacy files size the
  first window when no geometry exists) and ignores unknown keys as today.
  A `parse_i32_range` helper joins `parse_u32_range` in `src/core/parse.h`
  for the signed position keys; out-of-range values keep the default and warn
  through the existing settings-load warning path.

### Lifetime and threading

No new allocations, no changes to worker/main-thread ownership: geometry is
read and written only on the main thread, the cache fields sit in the
existing `Frontend` struct, and `Options` stays a plain struct. The per-frame
cost added is one `SDL_GetRenderOutputSize` call and one cached struct copy
on the presenting thread.

## Risks / Trade-offs

- [Window below one whole multiple resamples fractionally with nearest
  sampling, giving uneven pixels] -> Accepted: it only happens when the user
  shrinks the window below the base image, and the alternative (forcing the
  window bigger on a display-mode change) makes the window no longer
  user-owned. Integer fitting is used whenever it fits.
- [Saved position on a disconnected monitor reopens off-screen] -> The
  placement is validated against every display's usable bounds at startup;
  no intersection means recenter on the primary with the size clamped.
- [Maximized state is not remembered] -> Cache updates are skipped while
  maximized (same as fullscreen), so the next run reopens at the last
  unmaximized size. Remembering maximization is a possible follow-up.
- [Rollback to a build without window geometry] -> That build ignores the
  `window_*` keys and, since `scale=` is no longer written, falls back to its
  default scale. Geometry is lost but nothing breaks.

## Migration Plan

1. Land the frontend, shell, and settings changes together; legacy `psx.ini`
   files keep working through the retained `scale=` parse.
2. On the first save after upgrade, `scale=` disappears and `window_*` keys
   appear; the file stays readable by this build either way.
3. Rollback is a plain revert; the only residue is the settings file format
   note above.
