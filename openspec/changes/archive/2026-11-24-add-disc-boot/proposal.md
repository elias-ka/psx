# Proposal

## Why

`--cd` mounts a disc image but nothing starts from it. Without `--exe` the real
BIOS runs past the SCE logo into its shell and stalls in the shell's own
disc-boot path (`ResetCallback`), which depends on BIOS and kernel internals
this project deliberately avoids. The result the user wants is simpler: boot the
real BIOS, show the SCE logo, then start the game from the mounted disc.

Every standard PS1 disc already carries an ISO9660 volume whose `SYSTEM.CNF`
names the boot PS-EXE. The existing BIOS boot reaches `80030000h` — the start of
the shell GUI, after the SCE logo — and that address is already the sideload
hook. Loading the disc's boot executable at that hook produces the requested
flow without emulating the shell.

## What Changes

- Add ISO9660 boot-executable lookup to the disc layer: read the primary volume
  descriptor and root directory, find `SYSTEM.CNF`, parse its `BOOT` line, and
  read the named PS-EXE. Normalize separators, case, and the `;1` version
  suffix; support Mode 1/2352, Mode 2/2352, and 2048-byte ISO images.
- Copy only the boot executable into the arena. The image stays read-only.
- In the host entry point, when a disc is mounted and no host `--exe` is given,
  use the disc's boot executable as the sideload payload: the BIOS boots to the
  hook (SCE logo), then the game starts. A host `--exe` still overrides the
  disc. With no BIOS, load the disc executable directly, like a host PS-EXE.
- Report a clear error when the volume, `SYSTEM.CNF`, its `BOOT` line, or the
  executable is missing, instead of running the shell.

Out of scope: emulating the BIOS shell's own disc-boot code, CD audio, FMV/MDEC,
region switching, multi-disc images, and non-ISO9660 volumes.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/disc`: adds ISO9660 volume parsing and boot-executable extraction
  from the mounted image.
- `emulator/sideload`: adds a disc-supplied boot executable that replaces the
  host PS-EXE when none is given.

## Impact

- `src/v2/disc.h`, `src/v2/disc.cpp`: volume parsing and the boot-executable
  helper on top of `disc_read_sector`.
- `src/v2/main.cpp`: disc boot payload selection, host override, and diagnostics.
- `src/v2/test_base.cpp`: a synthetic ISO9660 volume test.
- No hardware behavior changes and no new dependency. The boot executable is
  copied into the persistent arena, the same way a host PS-EXE is today; the
  disc image itself remains a read-only mapping.
