# Design

## Context

See `proposal.md` for motivation. Current state that shapes the approach:

- `disc_load` maps a cue/bin or ISO and `disc_read_sector` returns a 2352-byte
  sector with the user-data window and Mode 2 submode already located
  ([disc.h](../../../src/v2/disc.h)). The image is read-only and outside the
  arena.
- The BIOS boot stops at `80030000h`, the start of the shell GUI after the SCE
  logo, and `sideload_step` loads a host PS-EXE there
  ([main.cpp](../../../src/v2/main.cpp)). Tests already rely on this hook.
- Running the BIOS into the shell and letting it boot the disc stalls in
  `ResetCallback` and would require shell and kernel internals the project
  avoids.

## Goals / Non-Goals

**Goals:**

- A mounted disc with no `--exe` boots the real BIOS and starts the disc's game.
- Standard PS1 ISO9660 volumes work for Mode 1/2352, Mode 2/2352, and ISO 2048.
- The image stays read-only; only the boot executable enters the arena.
- `--exe` keeps working and wins over the disc.

**Non-Goals:**

- Emulating the shell's own disc-boot sequence or its CD commands.
- CD audio, FMV/MDEC, region detection, or multi-disc handling.
- Mounting the ISO9660 tree for the guest; the emulated CD-ROM already serves
  file reads the game makes.

## Decisions

### Extract the disc executable at the existing hook

The host reads the volume itself and hands the boot executable to the existing
sideload path. The BIOS still runs normally to `80030000h`, so the SCE logo and
kernel setup are real, and the game starts at the same hook the test harness
uses.

Alternative considered: make the shell boot the disc. It would need the shell's
CD command sequence, the `_96_remove` callback flow, and more kernel/CD timing
than the project wants, and the current run already stalls there. Rejected.

### A small ISO9660 reader over `disc_read_sector`

Read LBA 16, require `CD001`, take the root directory record, then walk records
to `SYSTEM.CNF` and to the file named by `BOOT`. Directory records are read a
sector at a time into a stack buffer. Names are compared case-insensitively,
with a trailing `;1` version and a trailing dot stripped. The `BOOT` value may
carry `cdrom:`, `\` or `/` separators, and a subdirectory path.

The reader uses the sector's `data_offset` and `data_length`, so it handles
Mode 1 at offset 16, Mode 2 Form 1 at offset 24, and a 2048-byte ISO image at
offset 0 without special-casing the image type. Form 2 filesystem sectors are
not expected; a short window is treated as a malformed volume.

Alternative considered: mount the filesystem once and expose a file API. The
guest already talks to the emulated CD-ROM, so the only host need is the boot
executable. A full mount adds state and allocation for no behavior.

### Only the executable is copied

The boot executable is read into the persistent arena as a `Str`, exactly like
a host PS-EXE, and then loaded by the existing `psx_exe_load`. The image mapping
is untouched. The file is bounded by the PS-EXE size checks that already exist.

### Precedence and failure

A host `--exe` always wins. Otherwise a mounted disc supplies the executable.
If both are absent, the run is the current shell boot. If a disc is present but
its boot executable cannot be resolved, the emulator prints the diagnostic and
exits instead of falling through to a shell that stalls. With no BIOS, the disc
executable is loaded directly, matching the existing no-BIOS host PS-EXE path;
kernel-dependent games still need the BIOS.

## Data Layout and Lifetime

- The reader uses stack sector and directory buffers and one arena allocation
  for the executable.
- `Sideload::exe_data` already points into the persistent arena; no new lifetime
  is introduced.
- No new fields persist on the disc; the image stays a `FileMap`.

## Risks / Trade-offs

- **Non-ISO9660 or audio-only images.** → Report "no boot executable" rather
  than starting the shell.
- **A boot path in a subdirectory or with unusual case.** → Normalize both
  separators and case; compare against stripped directory names.
- **Multi-extent files.** → PS-EXE boot files are small and single-extent; a
  multi-extent entry resolves to its first extent. Revisit only if a game
  requires it.
- **Games that rely on shell state.** → The hook already works for sideloaded
  PS-EXEs; the disc executable starts in the same environment.
- **Region.** The disc loader still defaults to America; this change does not
  alter license handling.

## Migration Plan

1. Add the volume reader and its synthetic test.
2. Wire the disc executable into the sideload selection.
3. Verify SotN boots past the SCE logo and starts reading game data.
4. Run the full suite and the WAV hash check. `--exe` behavior is unchanged, so
   rollback is one commit.

## Open Questions

None that change the approach.
