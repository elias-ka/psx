# Proposal

## Why

`psx2` starts disc games by host-reading `SYSTEM.CNF` and the boot PS-EXE,
stopping the real BIOS at the shell entry (`80030000h`), and jumping into the
game. That bypasses the BIOS shell's CD initialization (`_96_init`) and file
boot path. Rayman and SotN both start and then stall in their linked CD library,
waiting for a CD sync/IRQ that never arrives; the games never issue a CD command
because the library was not initialized by the normal boot sequence.

The BIOS already runs. The missing step is letting it finish the disc boot
instead of substituting a host loader at the shell entry.

## What Changes

- **BREAKING** Disc games boot through the real BIOS shell: the BIOS reads
  `SYSTEM.CNF`, initializes the CD subsystem, loads the boot executable over the
  emulated CD-ROM, and jumps to it. The host SHALL NOT copy the disc's boot
  executable into RAM or stop the BIOS at the shell entry for disc games.
- Remove the host ISO9660 boot-executable lookup from the disc boot path. The
  disc layer keeps image, track, and sector services; the guest performs the
  filesystem and file reads.
- Keep the `80030000h` sideload hook only for a host `--exe` and the test
  harness. A disc with a host `--exe` still uses the host executable.
- Require a BIOS image for disc boot. Without one, report a diagnostic instead
  of host-loading the disc executable.
- Fix the CD-ROM command, response, and interrupt behavior needed by the BIOS
  shell boot, within the existing `emulator/cdrom` requirements.

Out of scope: an HLE BIOS, per-game shims, cheat devices, multi-disc images,
non-ISO9660 volumes, and CD audio or MDEC work that is not needed for boot.

## Capabilities

### New Capabilities

- `emulator/disc-boot`: Starting a mounted disc through the real BIOS shell,
  including the BIOS requirement, boot presentation, and the boundary between
  the BIOS boot and a host `--exe` sideload.

### Modified Capabilities

- `emulator/sideload`: The disc no longer supplies a sideloaded boot executable;
  the hook serves host `--exe` files and test programs only.
- `emulator/disc`: The boot executable is no longer read from the ISO9660 volume
  on the host boot path; the disc layer exposes image, track, and sector
  services to the guest.
- `emulator/cdrom`: adds the `ReadTOC` command and the command-pickup delay the
  BIOS shell needs during disc boot.
- `emulator/gpu`: keeps the field clock and GPUSTAT bit 31 usable when software
  programs an out-of-field `Y2`.

## Impact

- `src/v2/main.cpp`: disc boot selection; remove the disc sideload payload and
  require a BIOS for disc boot.
- `src/v2/disc.cpp`, `src/v2/disc.h`, `src/v2/disc_iso.cpp`: retire or demote the
  host ISO9660 boot lookup.
- `src/v2/cdrom.cpp`, `src/v2/cdrom.h`: shell boot command, response, and
  interrupt fixes if the boot spike finds gaps.
- `src/v2/test_harness.cpp`: keep the `80030000h` hook for `--exe` and tests.
- `src/v2/test_base.cpp`: update or remove tests that assume host boot
  extraction.
- Hardware references: `ps1_docs/kernelbios/cdrom-functions.md`,
  `ps1_docs/kernelbios/file-functions.md`,
  `ps1_docs/kernelbios/file-execute-and-flush-cache.md`, and
  `ps1_docs/cdr/cdromdrive.md`.
- No new dependency.
