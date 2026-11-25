# Proposal

## Why

The machine has no console region of its own. The disc's license area is the only
region source, and `psx2` passes a hardcoded `DiscRegion::America` whenever an
image has no license area (`src/v2/main.cpp`). A license-less ISO or a standalone
PS-EXE therefore tells the game through `GetID` and `Test 22h` that the console is
American, and a PAL title never sees PAL because the supplied BIOS is American and
sets NTSC. Non-USA titles should load and run on the region they were built for
without per-title patches.

Hardware references: `ps1_docs/cdr/cdromfileformats/executables.md` (PS-X EXE
region marker), `ps1_docs/cdr/cdromdrive.md` (GetID and Test 22h region strings),
`ps1_docs/cdr/cdromformat.md` (license area),
`ps1_docs/kernelbios/versions.md` (BIOS version-string region letter), and
`ps1_docs/gpu/display-control-commands-gp1.md` (PAL selection).

## What Changes

- Add a host `--region auto|america|europe|japan` option. `auto` resolves the
  console region from the sideloaded PS-EXE header at `0x4C`, then the mounted
  disc's license area, then the BIOS version string's region letter, then
  America.
- Give the machine a console region and use it as the disc loader's default
  region, replacing the hardcoded America.
- Report the console region from the CD-ROM `GetID` and `Test 22h` commands.
- When the console region is Europe, enter PAL video mode at game start, matching
  the state a PAL console's BIOS leaves behind. A later `GP1(08)` write from the
  game still wins.
- **BREAKING**: the CD-ROM region strings no longer derive from the disc license
  when a region is explicitly configured.

Out of scope: the documented region-mismatch read gate and its `40h` error,
per-region BIOS selection, the PAL console clock while NTSC mode is selected,
memory-card region naming, and the CD-init stall tracked by
`investigate-cd-init-completion`.

## Capabilities

### New Capabilities

- `emulator/console-region`: resolves which console the machine presents itself
  as, reports it through the CD-ROM region commands, and selects the video
  standard at game start.

### Modified Capabilities

- `emulator/cdrom`: `GetID` and `Test 22h` report the console region rather than
  the license-detected disc region.
- `emulator/gpu`: a Europe console enters PAL mode when the game starts.

## Impact

- `src/v2/main.cpp`: option parsing, region resolution, and the game-start hook.
- `src/v2/machine.h`, `src/v2/machine.cpp`: console-region state and the
  game-start video standard.
- `src/v2/disc.h`, `src/v2/disc.cpp`: the existing `default_region` parameter now
  receives the resolved region.
- `src/v2/cdrom.cpp`: region strings come from the machine.
- `src/v2/gpu.h`, `src/v2/gpu.cpp`: a PAL entry point shared with `GP1(08)`.
- `src/v2/test_base.cpp`: existing CD-ROM region checks follow the new source.
- Validation needs a PAL title; Ridge Racer (Europe) currently parks in the
  CD-init stall, so only region reporting and field timing are observable until
  that fix lands.
