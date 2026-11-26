# Proposal

## Why

The v2 core-system models - memory map, I/O decode, interrupt controller, DMA
controller, timers, and memory control - were written in separate passes, each
against the page it needed. A full read of `ps1_docs/system/` against
`src/v2/bus.cpp`, `interrupts.cpp`, `dma.cpp`, `timers.cpp`, and
`machine.cpp` finds a handful of documented behaviors that are missing or
implemented differently. None of them is the current boot blocker, but each one
is core behavior that later device work will keep building on, and several are
small and isolated enough to fix now.

## What Changes

- **I/O map**: SIO0 currently claims `1F801040h..1F80105Fh`, which swallows SIO1
  at `1F801050h`. Split the block and add a minimal SIO1: documented register
  offsets, ready status, and interrupt source 8.
- **Memory control**: the BIOS window never grows past 512 KiB because the
  `DEV2` Delay/Size size field is not applied, so the documented last-4-MiB BIOS
  mirror is unreachable. Drive the BIOS mirror from `1F801010h` bits 16-20,
  seed the documented boot values for the memory-control registers (they reset
  to zero today), and make Delay/Size bit 30 read as zero.
- **Interrupts**: device release paths clear `I_STAT` themselves, so an
  unacknowledged request can disappear (GPU IRQ1 when `GP1(02h)` clears the GPU
  flag; CD-ROM IRQ2 when `HINTSTS` drops). Make `I_STAT` software-acknowledged
  only, keeping the existing CD-ROM re-latch that protects the documented
  acknowledge order.
- **DMA**: `DPCR` drops bit 31; the documented `CHCR` mirror at `1F8010xCh` is
  missing; SyncMode 0 updates `MADR` on the CD-ROM and SPU channels even though
  hardware leaves it at the written value; SyncMode 1 never decrements
  `BCR`'s block count; and simultaneously pending channels start in channel
  order instead of `DPCR` priority.
- **Timers**: a `MODE` write clears `INTF` instead of setting it, so the first
  toggle-mode request is swallowed and one-shot toggle mode never fires at all;
  `GATF`/`GATM` synchronization (hblank/vblank reset, pause-until-first-event,
  Timer 2 stop) is not implemented.
- **Locked I/O ranges**: the documented gaps inside `1F801000h..1F801BFFh` are
  accepted as storage today; they should raise a bus error like any other
  unmapped address, subject to a boot/game regression check.

## Capabilities

### New Capabilities

- `emulator/sio1`: the serial port 1 register block, its ready status in the
  absence of a peer, and its interrupt source.

### Modified Capabilities

- `emulator/bus`: the `DEV2`-driven BIOS mirror, memory-control reset values,
  the Delay/Size read-only bit, and locked I/O ranges.
- `emulator/dma`: full `DPCR` storage, the `CHCR` mirror, `MADR`/`BCR`
  behavior per sync mode, and priority order for pending channels.
- `emulator/timers`: the `INTF` state after a `MODE` write and `GATF`/`GATM`
  synchronization.

## Impact

- `src/v2/machine.cpp`: memory-control register handling, BIOS mirror, SIO1
  dispatch, and the interrupt sync helpers.
- `src/v2/bus.cpp` / `bus.h`: BIOS mirror window, locked I/O ranges.
- `src/v2/dma.cpp` / `dma.h`: `DPCR`/`CHCR`/`MADR`/`BCR` and pending-channel
  ordering.
- `src/v2/timers.cpp` / `timers.h`: `INTF` state and `GATF`/`GATM`.
- `src/v2/interrupts.cpp`: only if the latch fix needs a controller-side change.
- New `src/v2/sio1.cpp` / `sio1.h`; MIO registration in `machine.cpp`.
- `src/v2/test_base.cpp`: only the existing bus/mirror checks, which must keep
  passing; hardware behavior is verified with the test ROMs and boot set, not
  with new hardware unit tests.

Hardware references: `ps1_docs/system/memorymap.md`, `iomap.md`,
`interrupts.md`, `dmachannels.md`, `timers.md`, `memorycontrol.md`,
`unpredictablethings.md`, and `ps1_docs/sio/serialinterfacessio.md`.

Out of scope: the on-die/SBUS partial-word write matrix in
`ps1_docs/system/partialwordwrites.md` (the bus keeps its current masked-store
model), the write queue, per-device SBUS cycle timings, DMA chopping,
slice interrupts, DREQ-paced transfer bursts, `DPCR` priority arbitration
(transfers run atomically), the PIO channel, 16 MiB DRAM
configurations, the scratchpad d-cache mode, the controller lightpen source 10,
and SPU IRQ9.
