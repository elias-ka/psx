# Proposal

## Why

`psx2` can boot the BIOS, sideload a PS-EXE, and run code, but it has no
CD-ROM drive. `0x1F801800..0x1F801803` currently fall through to the generic
`io_regs` byte array: software sees no disc, no table of contents, and no
sector data. Any program that calls the BIOS kernel's CD file functions (or a
library that drives the controller directly) cannot load its files, so games
cannot start.

The BIOS is already a working CD-ROM client at boot: it detects the disc, reads
its TOC and license, and loads the boot executable through the kernel. Adding
the controller makes that path work without needing a game to validate it.

## What Changes

- Add the CD-ROM decoder host interface at `0x1F801800..0x1F801803`: bank
  switching, parameter and result FIFOs, status flags, interrupt cause/mask/
  clear registers, and the sector data port.
- Add the command engine: Nop, Setloc, ReadN, ReadS, Pause, Stop, Standby, Init,
  Mute, Demute, Setfilter, Setmode, Getparam, GetlocL, GetlocP, GetTN, GetTD,
  SeekL, SeekP, Test subfunctions 20h/21h/22h, GetID, and Reset. Unsupported
  commands return the documented error cause.
- Queue interrupt causes so the acknowledge is delivered before the completion
  and a command written while a cause is visible is held instead of lost.
- Add the read engine: sector pacing at the single- and double-speed rates,
  newest-sector delivery, 2048- and 2340-byte data windows, the documented
  real-time XA filtering, and an end-of-disc cause.
- Add disc image support for raw 2352-byte BIN/CUE (Mode 1 and Mode 2, multiple
  tracks) and 2048-byte ISO images: track table, MSF conversion, and generated
  subchannel Q.
- Add DMA channel 3 (CD-ROM to RAM) and interrupt source 2.
- Add `--cd PATH` to the frontend. With no image the device stays inert, so
  existing BIOS, CPU, and GPU runs are unchanged.
- Add a `--trace-cd` diagnostic that logs commands, parameters, responses, and
  sector transfers for debugging.

Explicitly out of scope:

- SPU and any audio output. CD-DA and XA-ADPCM are not decoded and produce no
  sound; real-time XA sectors are dropped rather than delivered to the host.
- MDEC and full-motion video, Video CD commands, secret unlock commands,
  LibCrypt, GetQ, ReadTOC, SetSession, and multi-session discs.
- CHD, compressed, or subchannel-file images; multi-disc swapping; lid/eject
  and disc-change detection.
- Cycle-accurate command pickup, seek, spin-up, and buffer-overrun timing.
- Game-specific workarounds; these will follow once a retail image is available
  for testing.

## Capabilities

### New Capabilities

- `emulator/cdrom`: the CD-ROM decoder host interface, command/response state
  machine, interrupt causes, sector read engine, and CD-to-RAM DMA handshake.
- `emulator/disc`: disc image loading, track and session table, MSF addressing,
  sector extraction, and generated subchannel Q.

### Modified Capabilities

- `emulator/dma`: channel 3 gains a CD-ROM device transfer path in addition to
  the existing GPU and OTC channels.

## Impact

- New code: `src/v2/cdrom.h`, `src/v2/cdrom.cpp`, `src/v2/disc.h`,
  `src/v2/disc.cpp`.
- Modified code: `src/v2/machine.h`, `src/v2/machine.cpp`,
  `src/v2/interrupts.h`, `src/v2/dma.h`, `src/v2/dma.cpp`, `src/v2/main.cpp`,
  `src/v2/base.h`, `src/v2/base.cpp`, `src/v2/win32_base.cpp`,
  `src/v2/posix_base.cpp`, `src/v2/CMakeLists.txt`.
- The platform translation units gain a read-only file mapping helper so a disc
  image is not copied into the persistent arena.
- Validation: the BIOS boots a retail disc's boot executable through the real
  kernel; `psx2_test` covers disc-format and register-level fixed behavior.
  A retail image and a BIOS remain user-supplied and are not vendored.

Reference material:

- `ps1_docs/cdr/cdromdrive-overview.md` (chip split, command path, IRQ causes)
- `ps1_docs/cdr/cdromdrive.md` (registers, commands, responses, timings)
- `ps1_docs/cdr/cdromformat.md` (system area, ISO9660, sector formats)
- `ps1_docs/kernelbios/cdrom-functions.md` (what the kernel driver expects)
