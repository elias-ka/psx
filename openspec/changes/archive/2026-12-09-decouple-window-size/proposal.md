# Proposal

## Why

The window size is derived from the emulated picture: the window opens at a
stored whole-number multiple of the base image, its minimum size tracks the
current base image, and applying live presentation settings resizes it back to
that multiple. A size the user drags the window to is therefore neither kept
between runs nor safe from the next unrelated settings change, and a display
mode change can move the minimum out from under the existing window. The
window should be sized by the user and persisted like other settings, with the
picture fitted into it.

## What Changes

- The window owns its size and position. The application stores the windowed
  geometry in `psx.ini` and reopens at that geometry; geometry that no longer
  intersects any display is discarded (size kept, position recentered) rather
  than reopening off-screen.
- **BREAKING** `scale` stops being a persistent window-size setting. It
  becomes a one-shot sizing request: `--scale N` sizes the window for that run
  (overriding saved geometry), and the Window Size dropdown in Settings > Video
  resizes the window to N whole multiples of the current base image (0 = the
  largest multiple that fits the primary display). Selecting a size does not
  snap the window back later, and changing any other setting never resizes the
  window. Existing `psx.ini` files with only `scale =` still size the first
  window after the upgrade; the key is no longer written back.
- The picture is fitted into the current window: the presenter computes the
  largest whole-number multiple of the base image that fits the window and
  letterboxes the rest, centered. Below one whole multiple (only reachable by
  shrinking the window under the base image) the picture is fitted
  fractionally instead of the window being forced larger.
- The window minimum becomes a fixed 320x240 floor in every state (launcher
  and running), instead of tracking the current base image.
- SDL logical presentation is no longer used; the game pass and the shell pass
  both render in window coordinates, so the per-frame presentation toggle for
  the shell goes away.
- Unchanged: the 4:3 base-image correction, the default opening size (2x the
  320x240 base image before a machine exists, reduced to fit the desktop),
  display mode changes not resizing the window, and fullscreen.

Out of scope: fractional/smooth scaling modes and shaders, any change to the
emulated display area or its 4:3 correction, per-monitor scaling policy
beyond using render-output pixels for the picture fit, and high-DPI text
rescaling after launch.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `platform/display`: window sizing becomes user-owned and persisted; the
  whole-number presentation gains a fractional fallback below 1x; the minimum
  window size becomes a fixed floor instead of the base image.
- `platform/app-shell`: `psx.ini` persists window geometry; `--scale` and the
  Window Size dropdown are one-shot sizing requests rather than a stored setting,
  and applying other settings live no longer resizes the window.

## Impact

- `src/app/frontend_sdl.{h,cpp}`: initial placement from saved geometry,
  resize/move event tracking, manual integer-fit destination rect, removal of
  logical presentation and of the base-image minimum size.
- `src/app/main.cpp`: live settings no longer re-apply scale; window-size
  dropdown choices are applied as one-shot resizes; current windowed geometry is
  synced into the options snapshot that `psx.ini` stores.
- `src/app/ui.{h,cpp}`: the Scale combo becomes a Window Size dropdown that
  issues a resize command instead of editing a setting.
- `src/platform/options.{h,cpp}`, `src/platform/settings.{h,cpp}`,
  `src/core/parse.h`: window geometry fields and parsing, `psx.ini` reads for
  `window_x/y/width/height`, `--scale` records that it was given explicitly,
  and help text.
- No emulator-core changes; the GPU display area and frame capture are
  unaffected. This is host presentation, so `ps1_docs/gpu/` has no bearing
  beyond the existing display-area definition the capture already uses.
