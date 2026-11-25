# Design

## Context

See `proposal.md` for motivation. Current state that shapes the approach:

- `DiscRegion` (America/Europe/Japan) lives in `src/v2/disc.h` and is detected
  from the sector-4 license area.
- `disc_load` already takes a caller-supplied fallback region; only
  `src/v2/main.cpp` passes the hardcoded `DiscRegion::America`.
- `Cdrom` keeps a copy of the mounted `Disc` and reports `disc.region` from
  `GetID` and `Test 22h`.
- The GPU starts in NTSC after reset. `GP1(08)` writes `display_mode` and the
  GPUSTAT mode bits; `field_lines` is recomputed at the next field wrap, so a
  mode change takes effect at the next boundary.
- The PS-X EXE header carries a region marker at `0x4C`; both the `--exe` path
  and the disc boot path already hold the full executable bytes including the
  `0x800` header.
- The supplied BIOS is an American SCPH1001, and the game is sideloaded at the
  boot hook, so the BIOS leaves the GPU in NTSC.

Hardware references: `ps1_docs/cdr/cdromfileformats/executables.md`,
`ps1_docs/cdr/cdromdrive.md`, `ps1_docs/cdr/cdromformat.md`,
`ps1_docs/gpu/display-control-commands-gp1.md`.

## Goals / Non-Goals

**Goals:**

- One console region owned by the machine and used by the CD-ROM and GPU.
- Zero-flag startup for licensed discs and headed PS-EXEs.
- No allocation and no new persistent storage; the region is a one-byte enum.

**Non-Goals:**

- Region-mismatch read errors, per-region BIOS selection, memory-card region
  naming.
- The PAL console clock while NTSC mode is selected (mismatched console/mode
  timing stays as today).
- Reworking `disc.region`; the disc keeps reporting what its license area said.

## Decisions

### 1. Share one region enum

Move the three-value enum to `src/v2/region.h` as `ConsoleRegion` (`Region` is
already the bus I/O map entry) and keep `using DiscRegion = ConsoleRegion;` in
`disc.h` so existing call sites and tests keep compiling. New code uses
`ConsoleRegion`.

`MachineConfig` gains `ConsoleRegion region = ConsoleRegion::America`, and
`Machine` stores it. `Cdrom` also gets a `region` field, because the CD command
handlers take `Cdrom*` and a back-pointer to the machine would add indirection
to the hot register path. `cdrom_reset` preserves it the way it already
preserves `disc` and `trace`. The region is configuration, so `machine_reset`
leaves it alone.

### 2. Resolve in the host, detect with a pure helper

`src/v2/region.cpp` gets two helpers:

- `ConsoleRegion region_from_exe(Str exe_data, ConsoleRegion fallback)` scans the
  marker at `0x4C` for the documented `for Europe area`, `for Japan area`, and
  `for North America area` strings (case-insensitive).
- `ConsoleRegion region_from_bios(Str bios_data, ConsoleRegion fallback)` reads
  the version string at `0x7FF32` (file offset for `0xBFC7FF32`), requires the
  `System ROM Version ` prefix, and maps the last letter before the terminator:
  `A` to America, `E` to Europe, `J` to Japan. A missing, masked, or
  letter-less version string returns the fallback.

Both are read-only views over bytes the caller already owns; no arena
interaction.

`main.cpp` resolves in this order without adding an `Unknown` enum value:

1. `--region` names `america`, `europe`, or `japan`; `auto` is the default.
2. The BIOS region, used as the disc's default so a license-less image reports
   the console's region rather than America.
3. `region_from_exe(sideload.exe_data, disc_or_bios_fallback)`.
4. If no explicit or header region, the loaded disc's `region` wins.
5. Pass the result into `MachineConfig.region`.

`--region` is parsed with the existing CLI helpers and rejected with a clear
message on an unknown value. The GPU test runner's `--region x,y,w,h` is a
different binary and keeps its meaning.

### 3. Apply the video standard at game start

`psx_exe_load` is the single "game starts here" point for the host, the test
harness, and the runners. At its end, call `gpu_apply_region(&machine->gpu,
machine->region)`: for Europe it sets `display_mode` bit 3 and the matching
GPUSTAT bits, for the other regions it clears them. The GP1(08) handler is
refactored to share that bit-laying code, so the region path cannot drift from
the documented mode write. Because `field_lines` is recomputed at the field
wrap, the field in progress finishes at its current length and every following
field uses the new standard. The game's own `GP1(08)` write still wins. The `--audio-stats` line reports the
final video standard, field duration, frame count, and fps, so the PAL path is
measurable without inspecting VRAM.

Alternatives: apply at `machine_create` (rejected: the American BIOS boots
afterwards and overwrites it); apply only in `main` (rejected: the test harness
and runners would diverge from the host); apply in the GPU reset (rejected:
reset must restore documented power-on NTSC state).

### 4. CD commands report the console region

`cdrom_region_string` and `GetID` read `cdrom->region`. The disc's license
result stays in `disc.region` for the disc model and tests; nothing in the CD
path consumes it anymore. When a user forces a region that differs from the
disc, reads still succeed - the documented mismatch gate is intentionally left
out, consistent with the project's high-level stance.

## Risks / Trade-offs

- **A PAL title that deliberately wants 60 Hz is forced to PAL at start.** It
  can write `GP1(08)`, and `--region america` remains an escape hatch.
- **Header markers vary in homebrew images.** A zero-filled header falls
  through to the disc license and then America; `--region` covers the rest.
- **Older or masked BIOS dumps have no region letter.** SCPH-1000 and
  `..XXX..` version strings fall through to America; `--region` covers them.
- **The BIOS already set NTSC before the sideload, so the first field is
  NTSC.** Applying at the sideload hook and letting the next boundary switch
  matches the documented `GP1(08)` timing rather than inventing a mid-field
  jump.
- **Ridge Racer (Europe) cannot validate end-to-end yet.** It parks in the
  CD-init stall tracked by `investigate-cd-init-completion`; validation is
  limited to region reporting, GPUSTAT, and field timing until that fix lands.
- **Existing region checks in `test_base.cpp` set `disc.region` directly.** They
  must configure the machine region instead; otherwise they would pass for the
  wrong reason.

## Migration Plan

1. Move the enum to `region.h` with the `DiscRegion` alias; no behavior change.
2. Add machine and CD-ROM region state plus `--region` parsing and detection.
3. Switch the CD region commands and add the game-start PAL application.
4. Update the existing region checks, build `psx2`, `psx2_test`, and the CPU
   runners, then validate on a PAL title and the usual regression suites.

## Open Questions

None. The remaining region behaviours (mismatch gate, BIOS selection, PAL
console clock) are explicitly out of scope, and their specs can be added when
that work starts.
