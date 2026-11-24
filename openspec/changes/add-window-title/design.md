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
2. The mounted disc's title: CUE `TITLE` before the first `TRACK`, otherwise
   the ISO9660 primary-volume identifier.
3. Empty: the window title stays `psx2`.

A disc's boot executable name (`slus_000.67`) is not used as a title; it is an
ID, not a game name. A BIOS-only run has no title.

*Alternatives considered:* the PS-X EXE header (no title field); the disc file
name (`game.cue` is often not the game name); the boot executable name
(unreadable).

### 2. Disc title storage

`Disc` gets a fixed `char title[DISC_TITLE_SIZE]` plus `title_len`; `disc_clear`
already zeroes the struct. A helper trims leading/trailing spaces and trailing
NULs, copies at most `DISC_TITLE_SIZE - 1` bytes, and null-terminates. The CUE
parser sets it from `TITLE` only while `track_count == 0` (disc-level, not a
track title). After a CUE parse or a direct `.iso`/`.bin` load, if no title was
set, the loader reads LBA 16, verifies `CD001`, and takes bytes 40-71 of the
primary volume descriptor as the volume identifier.

*Alternatives considered:* storing a `Str` that points into the mapped CUE
file (the mapping is released after parse); a dynamic string (arena lifetime
would complicate `Disc`); reading the volume ID before the tracks are built
(needs the track model).

### 3. Window title composition

`frontend_create` takes a `Str title`. It builds `psx2 | <title>` in the
persistent arena when the title is non-empty and `psx2` otherwise, converts it
to a C string, and passes it to `SDL_CreateWindowAndRenderer`. The arena lives
for the process, so the title storage outlives the window. Nothing calls
`SDL_SetWindowTitle` later; a video-mode change does not touch the title.

*Alternatives considered:* a fixed stack buffer in `frontend_create` (fine, but
the arena is already there); setting the title after creation with
`SDL_SetWindowTitle` (a visible flicker for no gain).

### 4. Host executable stem

A small `path_stem` helper takes the last `/` or `\` component and removes the
final extension. It uses the existing `Str` slicing helpers and returns an
empty view for an empty path, so no null-pointer arithmetic. The stem is
truncated by the window-title buffer if it is unusually long.

## Risks / Trade-offs

- **ISO volume IDs are uppercase and space-padded.** → Trim spaces and NULs;
  uppercase is acceptable and matches the disc.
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
