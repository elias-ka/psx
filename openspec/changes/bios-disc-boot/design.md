# Design

## Context

See `proposal.md` - Why.

The current disc path is host-driven:

- `disc_load` maps the cue/bin or ISO image and exposes sectors
  (`src/v2/disc.cpp`).
- `disc_boot_exe` host-parses the ISO9660 volume, reads `SYSTEM.CNF`, and copies
  the boot PS-EXE into the persistent arena (`src/v2/disc_iso.cpp`).
- `main.cpp` uses that copy to choose the console region and to set the
  sideload payload.
- `sideload_step` stops the BIOS at `80030000h` and `psx_exe_load` copies the
  EXE into RAM and jumps to its entry (`src/v2/main.cpp`,
  `src/v2/test_harness.cpp`).
- The emulated CD-ROM still serves the game's later reads, but the BIOS shell's
  own CD initialization and file boot are never executed.

The archived `add-disc-boot` change recorded that running the BIOS into the
shell and letting it boot the disc stalls in `ResetCallback`, so it chose the
host shortcut. That shortcut is the source of the current boot problems.

## Goals / Non-Goals

**Goals:**

- Boot a mounted disc by running the real BIOS through its shell boot path.
- Remove the host-side disc executable copy and the shell-entry interception for
  disc games.
- Keep the host `--exe` sideload and the test harness hook unchanged.
- Fix the CD-ROM behavior needed by the BIOS shell, using the documented
  command and interrupt rules.

**Non-Goals:**

- An HLE BIOS or per-game boot workarounds.
- Reimplementing the shell or kernel in the host.
- CD audio, MDEC playback, or multi-disc handling beyond the existing device
  behavior.
- Supporting disc boot without a BIOS image.

## Decisions

### Run the BIOS through the shell for disc games

When a BIOS and a disc are supplied without `--exe`, the emulator will not call
`disc_boot_exe`, will not fill `Sideload::exe_data`, and will leave
`Sideload::pending` false. The BIOS runs from reset; the existing
`sideload_step` becomes a no-op and `ack_watch` acknowledges the shell-entry
observation without loading anything. The BIOS then reads `SYSTEM.CNF` and the
boot executable through the emulated CD-ROM.

Alternative considered: keep the host extraction and add a small `_96_init`
shim before the jump. Rejected: it fixes one observed symptom but does not give
the game the shell's file and CD state, so the next game can fail in a different
way.

Alternative considered: an HLE BIOS that emulates the boot functions directly.
Rejected: it duplicates the real ROM and conflicts with the project's
high-level-emulation rule to run the supplied BIOS.

### Keep the sideload hook for host PS-EXE files and tests

The `80030000h` hook stays for `--exe` and the test harness. `psx_exe_load`,
the host EXE region hint, and the sideload budget are unchanged for that path.
When `sideload.pending` is false, the hook is only an observation point: the
scheduler stops, `ack_watch` acknowledges, and the BIOS continues executing.

Alternative considered: remove the hook entirely. Rejected: the test ROMs and
`--exe` users rely on it, and it remains the fastest way to run self-contained
PS-EXE programs.

### Require a BIOS for disc boot

A disc without a BIOS cannot run the shell. `main.cpp` will report a diagnostic
and exit instead of host-loading the disc executable. A host `--exe` without a
BIOS keeps the existing direct-load path.

Alternative considered: keep a no-BIOS fallback that host-loads the disc EXE.
Rejected: it silently runs a kernel-dependent game without a kernel and
preserves the boot gap the change is removing.

### Remove the host ISO9660 boot reader

`disc_boot_exe`, `disc_iso.cpp`, and their tests leave the build. The disc layer
keeps image loading, the track table, MSF/LBA conversion, sector windows, and
region detection. The guest shell resolves `SYSTEM.CNF` and the executable
through the emulated CD-ROM.

Alternative considered: keep the reader as a best-effort diagnostic. Rejected:
it adds a second filesystem implementation to maintain and a second source of
truth for the boot path. The disc title/region already come from the cue and the
license area.

### Audit and fix the CD controller against the documented shell behavior

The BIOS shell uses `_96_init` and the CD file functions. The controller must
deliver the documented command sequence: an acknowledge cause, then a
completion, data-ready, or error cause, with later causes held until the visible
one is cleared. The existing `emulator/cdrom` requirements already define this
behavior; the implementation will be checked against them and fixed where the
shell's boot exposes a gap.

The first step is a diagnostic spike: run the BIOS with the disc sideload
disabled, trace CD commands and device accesses, and record where the shell
stops. The fix must be a documented device behavior, not a game-specific
workaround. If the shell stops on kernel behavior that is not a device
requirement, stop and record that finding instead of adding an HLE path.

References: `ps1_docs/cdr/cdromdrive.md`,
`ps1_docs/kernelbios/cdrom-functions.md`,
`ps1_docs/kernelbios/file-functions.md`, and
`ps1_docs/kernelbios/file-execute-and-flush-cache.md`.

## Data Layout and Lifetime

- The disc image stays in its read-only `FileMap`; no image bytes enter the
  persistent arena.
- Disc boot no longer allocates a copy of the boot executable in the arena. The
  BIOS loads it into `Bus::ram`, which is already arena-owned by the machine.
- `--exe` still reads the host file into the persistent arena and
  `psx_exe_load` copies it to RAM; that path is unchanged.
- The `Disc` value remains a stack local in `main` and outlives the run; the
  CD-ROM keeps its struct copy and reads through the mapped files.
- No new persistent allocation is introduced.

## Timing and Accuracy

- Disc boot now includes the BIOS shell, so the boot is longer than the current
  SCE-logo-to-hook path. The window worker keeps presenting completed fields;
  the headless loop runs until stopped.
- `HARNESS_DEFAULT_BUDGET` remains a sideload budget only. A disc boot is not
  bounded by it because there is no host payload to hand off.
- CD command timing and interrupt ordering follow the documented rule rather
  than a fixed cycle count chosen for one game. The spike records any delay or
  ordering that the shell needs, and the fix is expressed as the documented
  behavior in `emulator/cdrom`.
- The BIOS boot is deterministic in emulated cycles; only the host presentation
  rate varies.

## Finding: the BIOS shell disc boot works

Reproduced with the disc sideload disabled and the BIOS allowed to run past
`80030000h` (Rayman, `SCPH-102B.BIN`, headless, `--trace-cd`):

- The shell prints `ResetCallback: _96_remove ..` and the controller version,
  then continues. The bootstrap loader reads `SYSTEM.CNF`, reports
  `BOOT = cdrom:\SLES_000.49;1`, and loads the EXE.
- The shell prints `EXEC:PC0(801aa610)`, `Execute !`, and starts the game at
  `801aa610`. CD `Setloc`/`SeekL`/`Setmode`/`ReadN` commands and sector reads
  follow; the loader reaches `Pause`.
- The first game startup then spent its time in a VSync timeout. The game
  programs `Y2 = 293h` in a 314-line PAL field. The old VBlank check suppressed
  IRQ0 when `Y2` was outside the field, so the game's VSync callback counter
  never advanced; the old GPUSTAT bit 31 also stayed constant outside the
  `Y1..Y2` window.
- Keeping the field-boundary IRQ0 when `Y2` is out of range, and reporting bit
  31 from the active scanline across the visible picture, lets the game's VSync
  loop advance. A VRAM dump at field 2001 shows the Rayman language-selection
  screen (English / Francais / Deutsch) on the 320x256 PAL display.

The CD side needed the documented command-pickup delay (`~1.5 ms`, `~2.4 ms` for
`Init`) and `ReadTOC` (`1Eh`). These are device behaviors, not shell HLE. The
GPU IRQ/bit-31 change deliberately keeps the field clock alive for software
that programs an out-of-field `Y2`; the GPU spec delta records that trade-off.

## Risks / Trade-offs

- **Command-pickup timing and the GPU field clock are approximations.** -> They
  match the documented pickup/field order and the working game progress; the
  GPU IRQ/bit-31 deviation is recorded in the spec delta. Keep `--exe` and the
  current test suite green.
- **Out-of-field `Y2` no longer suppresses IRQ0 as the strict hardware note
  says.** -> This keeps the field clock alive for software that relies on it;
  the trade-off is explicit and reversible if a game needs the suppression.
- **Removing the host ISO reader loses the EXE header region hint.** -> Region
  already comes from the disc license, the BIOS version, or `--region`; host
  `--exe` keeps `region_from_exe`.
- **Disc boot is slower and has no host-side failure early.** -> The frontend
  presents boot fields, and a missing BIOS is reported before the machine is
  created.
- **No BIOS means no disc boot.** -> Report a clear diagnostic; the `--exe`
  no-BIOS path remains available for self-contained programs.

## Migration Plan

1. Spike the full BIOS shell boot with the disc sideload disabled and record the
   stall point and any CD gaps.
2. Change the disc boot selection in `main.cpp` and require a BIOS.
3. Fix the CD controller behavior exposed by the spike.
4. Remove `disc_boot_exe`, `disc_iso.cpp`, and the tests that assume host boot
   extraction.
5. Verify Rayman and SotN reach the game, `--exe` still sideloads, and a
   no-BIOS disc reports the diagnostic.

Rollback is a revert of the boot-selection commit plus the CD fixes; the disc
image and CD device paths are unchanged.
