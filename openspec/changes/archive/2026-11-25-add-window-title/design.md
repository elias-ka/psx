# Design

## Context

See `proposal.md`. The window title is the string passed to
`SDL_CreateWindowAndRenderer` in `frontend_sdl.cpp`, currently `"psx2"`. The
PS-X EXE header has no game-title field; it carries a region marker only
(`ps1_docs/cdr/cdromfileformats/executables.md`). A disc has two usable title
sources: a CUE `TITLE` directive and the ISO9660 primary-volume identifier.

## Goals / Non-Goals

**Goals:**

- Pick one readable title at load time and show `psx2 | <title>`.
- Keep the disc model POD and arena-free.
- Keep the title stable for the session.

**Non-Goals:**

- No runtime disc mount/eject and no title refresh.
- No track titles, memory-card titles, or PS-X EXE header title parsing.
- No font or window-manager-specific escaping; SDL receives UTF-8 bytes.

## Decisions

### 1. Title sources and precedence

The title is chosen once, in this order:

1. A host `--exe` path: its file stem (`CPUADDU.exe` -> `CPUADDU`). This is the
   program the user explicitly asked to run.
2. The mounted disc's title: CUE `TITLE` before the first `TRACK`; otherwise a
   real ISO9660 primary-volume title; otherwise the image file stem when the
   volume identifier is a serial (`SCUS-94900` -> use
   `Crash Bandicoot (USA)`); otherwise the serial itself.
3. Empty: the window title stays `psx2`.

A disc's boot executable name (`slus_000.67`) is not used as a title; it is an
ID, not a game name. A BIOS-only run has no title. Library-style suffixes are
kept verbatim, so `Crash Bandicoot (USA)` is the title; the user can rename the
image if they want a shorter one.

*Alternatives considered:* the PS-X EXE header (no title field); the boot
executable name (unreadable); stripping trailing `(USA)` and similar tags
(rejected: it mutates a name the user chose and can eat a real subtitle).

### 2. Disc title storage

`Disc` gets a fixed `char title[DISC_TITLE_SIZE]` plus `title_len`; `disc_clear`
already zeroes the struct. A helper trims leading/trailing spaces and trailing
NULs, copies at most `DISC_TITLE_SIZE - 1` bytes, and null-terminates. The CUE
parser sets it from `TITLE` only while `track_count == 0` (disc-level, not a
track title). After a CUE parse or a direct `.iso`/`.bin` load, the loader
reads LBA 16, verifies `CD001`, and takes bytes 40-71 of the primary volume
descriptor. A volume identifier matching four uppercase letters, an optional
`-`/`_`, and five digits is treated as a serial; in that case the image file
stem wins. Otherwise the volume title wins. The stem is used verbatim.

*Alternatives considered:* storing a `Str` that points into the mapped CUE
file (the mapping is released after parse); a dynamic string (arena lifetime
would complicate `Disc`); stripping `(USA)`-style suffixes (rejected: the user
asked to keep them).

### 3. Window title composition

`frontend_create` takes a `Str title`. It builds `psx2 | <title>` in the
persistent arena when the title is non-empty and `psx2` otherwise, converts it
to a C string, and passes it to `SDL_CreateWindowAndRenderer`. The arena lives
for the process, so the title storage outlives the window. Nothing calls
`SDL_SetWindowTitle` later; a video-mode change does not touch the title.

*Alternatives considered:* a fixed stack buffer in `frontend_create` (fine, but
the arena is already there); setting the title after creation with
`SDL_SetWindowTitle` (a visible flicker for no gain).

### 4. Path stem

A small `path_stem` helper in `base.h` takes the last `/` or `\` component and
removes the final extension. It uses the existing `Str` slicing helpers and
returns an empty view for an empty path, so no null-pointer arithmetic. It is
used both for the disc image title and for a host `--exe` title. The stem is
truncated by the window-title buffer if it is unusually long.

## Risks / Trade-offs

- **ISO volume IDs are uppercase and space-padded, and often serials.** → Trim
  spaces and NULs; a serial-shaped identifier loses to the image file stem.
- **CUE `TITLE` can be track-level.** → Only accept it before the first
  `TRACK`; later titles are ignored.
- **A title can contain non-ASCII bytes.** → Pass the bytes through; SDL
  window titles are UTF-8.
- **Very long titles.** → The disc buffer is fixed and the window title is
  built from it; the stem is a view into `argv`, bounded by the process
  argument.
- **No title source is available.** → Show `psx2`; the behavior is explicit in
  the spec.

## Migration Plan

1. Add disc title storage, CUE `TITLE`, and the volume-ID fallback; extend the
   disc tests.
2. Add `path_stem`, the `Sideload` title, and the `frontend_create` parameter;
   build and run the windowed `--help` path.
3. Run the suite and validate; archive.

## Open Questions

- None. The title source precedence is settled; a future runtime mount feature
  would need its own title-refresh requirement.
