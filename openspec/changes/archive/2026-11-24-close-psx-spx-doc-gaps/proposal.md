# Proposal

## Why

`ps1_docs/` was refreshed to the current psx-spx tree, which added real hardware
detail beyond the register renames: the CD-ROM command list now spells out the
`MotorOn` error paths, the Pause-during-seek failure, and the CDDA/region gate on
reads, and `memorycontrol.md` now documents the DRAM controller's bank-size bits.
Two of our device models were written against the older text, so they accept
sequences real hardware rejects and ignore a register the BIOS and at least one
retail game drive.

## What Changes

- Command `07h` is renamed from `Standby` to `MotorOn` and gains its documented
  error paths: `20h` when the motor is already spinning, `80h` with no disc.
  **BREAKING** for any caller of `CDROM_CMD_STANDBY`.
- `Pause` no longer cancels an in-flight seek. While a seek is pending it fails
  with `80h`, covering explicit `SeekL`/`SeekP` and the implicit seek that starts
  `ReadN`/`ReadS`/`Play`.
- `ReadN`/`ReadS` reject audio sectors with `40h` unless `Setmode`'s CDDA bit is
  set.
- A second `Init` issued while the first Init's completion is still queued is
  dropped silently, with neither an acknowledge nor an error.
- `1F801060h` (DRAM_CTRL) becomes a real register: bits 8-11 select the RAM bank
  sizes and therefore the size of the RAM mirror window, replacing the fixed
  reset-time configuration.
- Naming note only, no behavior: the refreshed iomap renames several registers we
  spell the old way (`SIO0_STAT`/`SIO0_CTRL`/`SIO0_BAUD` to `SR`/`CR`/`BR`,
  `SPU_OFFSET_SPUCNT`/`SPUSTAT` to `ATTR`/`STATX`). That rename is mechanical and
  observable-behavior-neutral, so it is recorded here and handled as its own
  commit rather than as spec-visible work.

Out of scope: `GetQ` (`1Dh`), which stays unimplemented and answers `40h`; the
documented region-mismatch gate on reads, which has no source of truth here
because the emulator has no console-region model and always reports the loaded
disc's region; audio track/`Setloc` accuracy beyond the current model; `Init`
parameter handling; and the CPU/GPU/SPU pinout material added by the same doc
refresh, which describes hardware this emulator does not model.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `emulator/cdrom`: `MotorOn` replaces `Standby` and gains its error paths;
  `Pause` fails during a seek instead of cancelling it; read commands gate audio
  sectors on CDDA; a repeated `Init` is dropped while the first is still
  completing.
- `emulator/bus`: the existing "Mirrors follow memory control" requirement
  becomes live — DRAM_CTRL bits 8-11 configure the RAM mirror window instead of
  it being fixed at reset.

## Impact

- `src/v2/cdrom.h`, `src/v2/cdrom.cpp`: command enumeration rename, `MotorOn`
  error paths, Pause/seek interaction, read gating, Init coalescing.
- `src/v2/bus.cpp`, `src/v2/bus.h`: `1F801060h` handling; `bus_set_ram_mirror`
  becomes a caller from the register path rather than test-only.
- `src/v2/dma.cpp`: no change needed. The linked-list end marker already stops on
  any node address at or above the mirror size and raises the DICR bus error,
  which is exactly the behavior `dmachannels.md` now describes.
- No new dependencies, no build-system change.

Hardware references: `ps1_docs/cdr/cdromdrive.md` (command list, MotorOn, Pause,
Read, Init), `ps1_docs/system/memorycontrol.md` (DRAM_CTRL bits 8-11, SetMem),
`ps1_docs/system/iomap.md` (register names, rename table).
