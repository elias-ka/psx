# Design

## Context

This change comes from a page-by-page audit of the v2 core system against
`ps1_docs/system/memorymap.md`, `iomap.md`, `interrupts.md`, `dmachannels.md`,
`timers.md`, `memorycontrol.md`, and `unpredictablethings.md`. The audited code
is `bus.cpp`, `machine.cpp`, `interrupts.cpp`, `dma.cpp`, `timers.cpp`,
`sio0.cpp`, and the GPU's scanline clock.

Everything below is a model correction, not new emulated hardware. No new
subsystem is added beyond the minimal SIO1 register block that the I/O map
already documents.

## Goals / Non-Goals

**Goals**

- Decode SIO1 where the I/O map says it lives, without disturbing SIO0.
- Make the memory-control registers behave like a booted console: documented
  reset values, the `DEV2`-driven BIOS window, and the read-only Delay/Size
  bit.
- Make `I_STAT` a software-acknowledged latch for every source.
- Make the DMA register state and sync-mode bookkeeping match
  `dmachannels.md`.
- Make timer `INTF` and `GATF`/`GATM` match `timers.md`.
- Report bus errors on the documented locked I/O ranges.

**Non-Goals**

- The partial-word write matrix in `partialwordwrites.md`. The bus keeps its
  current masked-store model; this change does not refactor write widths.
- The write queue, per-device SBUS cycle timings, DMA chopping, slice and
  linked-list sub-interrupts, DREQ-driven burst pacing, the PIO channel,
  16 MiB DRAM configurations, the scratchpad d-cache mode, and SPU IRQ9.
- Relocating `DEV0`/`DEV8` (the base-address registers are stored and read back,
  but the map stays fixed), and enforcing each expansion region's configured
  size.
- `GATM` 0 and 2 (pause during the blanking window). See the accuracy section.

## Decisions

### SIO1 is a second small module in `machine.cpp`'s I/O handler

Add `sio1.h`/`sio1.cpp` with a `Sio1` struct held by value in `Machine` (no
allocation, same lifetime as the other devices). `machine_create` calls
`sio1_reset`, and `machine_reset` does the same.

`machine_io_read/write` currently treats `1F801040h..1F80105Fh` as SIO0. Shrink
that branch to `SIO0_IO_OFFSET + 0x10` and add an SIO1 branch for
`1F801050h..1F80105Fh`. Dispatch inside `sio1_read/write` by offset, mirroring
`sio0.cpp`.

Register state is MR, CR, BR, and the internal `1F80105Ch` value. SR is
computed: `TXRDY | TXU | CTS<<8` (bit 0, bit 2, bit 8), with RXRDY clear because
no peer exists. A DR write with TXEN is acknowledged immediately; RXEN never
produces a byte. The `1F80105Ch` internal register is plain storage; the
documented byte-swap and character-length trim have no known consumer.

Interrupt source 8 mirrors SIO0's pattern: `sio1_step` returns a sticky
request, `machine_step`/`machine_service_slow` raise source 8 on its rising
edge, and CR bit 4 (`ERRRST`) or bit 6 (`INTRST`) clears it. TXIEN requests
while the transmitter is ready; RXIEN never requests.

*Alternative considered:* folding SIO1 into `sio0.cpp`. Rejected because the two
units share no protocol, and SIO0's request countdown is controller-specific.

*Timing:* a written byte completes in the same service pass. Real SIO1 shifts a
start bit, data bits, and a stop bit at the programmed baud rate; nothing in
the current test set waits on it, and a byte-complete delay can be added later
without changing the register contract.

### Memory control stays byte storage with three corrections

`io_regs` keeps the registers as bytes, which preserves the existing readback
behavior. Three hooks are added:

1. **Boot seed.** `machine_seed_io_regs` writes the documented boot values
   instead of only `DRAM_CTRL`: `DEV0_ADDR`, `DEV8_ADDR`, the six Delay/Size
   registers, `COM_DELAY`, and `DRAM_CTRL`. `machine_reset` zeroes the array and
   re-seeds it, so reset is deterministic. `DEV0_ADDR` and `DEV8_ADDR` are stored
   only; the physical map stays fixed because no game relocates it.
2. **`DEV2` window.** After a write that intersects `1F801010h..1F801013h`,
   `machine_apply_dev2_window` reads the assembled word, takes bits 16-20, and
   calls `bus_set_bios_mirror(bus, N >= 22)`. N=19 keeps the 512 KiB image; N=22
   maps the 512 KiB image repeated through `1FC00000h..1FFFFFFFh` with the
   existing host mask. Intermediate sizes are treated as 512 KiB; the
   documentation only gives the default and the 4 MiB mirror, and no consumer
   uses anything between.
3. **Delay/Size bit 30.** `machine_io_read` clears bit 30 of an assembled word
   that lands in `1F801008h..1F80101Ch`. The store path keeps the byte, so the
   readback is the only observable rule the documentation states.

`COM_DELAY` keeps its existing effect: it selects the 27- or 33-cycle BIOS
access cost. Other Delay/Size timings remain unmodelled; the CPU cost table
already approximates the SBUS.

### Locked I/O ranges set the bus fault flag

`machine_io_read/write` checks a static table of the documented locked ranges
before falling through to storage. A hit sets `machine->bus.fault = true` and
returns zero (read) or ignores the store. The bus clears `fault` before the
access and the CPU checks it afterwards, and DMA checks it after every bus
access, so both paths see the error. `1F8010F8h..1F8010FFh` stays ignored, not
faulted, because `iomap.md` lists it as "unknown" and `unpredictablethings.md`
marks it `IGNORE`.

The table covers only the I/O block. The expansion, BIOS, and scratchpad window
sizes are configured by the same memory-control registers but are not enforced;
those regions keep their current fixed extents.

*Alternative considered:* registering each documented I/O sub-block as its own
`Region` and leaving the gaps unregistered so `find_region` faults. That is
cleaner in principle, but it reorders every device registration in
`machine_create` and makes the SIO0/SIO1 split a registration problem. The
local table is smaller and reversible if the region split happens later.

### `I_STAT` is only cleared by software

`sync_gpu_irq` and `sync_cdrom_irq` stop calling `interrupts_clear` when the
device line drops. They keep a local `irq_line` flag for edge detection, so a
later rising edge raises the source again. The CD-ROM acknowledge re-latch in
`machine_interrupts_write` stays: if software acknowledges `I_STAT` before
clearing `HINTSTS`, the still-high level re-asserts the request, which is the
behavior the kernel's correct acknowledge order expects.

The consequence is documented hardware behavior: software that never
acknowledges a source keeps the CPU interrupt line asserted. All test BIOSes and
the titles in the boot set acknowledge in the handler.

*Coordination:* `complete-cdrom`, `fix-vblank-event-dispatch`, and the
in-flight `complete-sio0-pad-card` edits also touch `machine.cpp`/`sio0.*`.
Land this after them, or rebase the two `sync_*` edits and the SIO0 range split.

### DMA register state is brought in line, transfer scheduling is not

- `DPCR` stores the full 32-bit write. The old `& 0x7FFFFFFF` mask is dropped;
  bit 31 has no effect but reads back.
- `dma_read/write` normalizes `reg = offset & 0xC` and maps `0xC` to the
  channel's `CHCR` slot, so `1F8010x8h` and `1F8010xCh` are the same register in
  both directions.
- The channel runners take the sync mode as data. SyncMode 0 leaves `MADR` and
  `BCR` untouched (this changes the CD-ROM and SPU runners, which currently
  write `MADR` back). SyncMode 1 advances `MADR` as today and moves
  `BCR` bits 16-31 to zero once the block count is consumed. SyncMode 2 keeps
  its existing `MADR` walk and end marker.

Transfers remain atomic between block boundaries: the whole transfer runs in
one service pass, so `BA` goes from its written value to zero in one step and a
software write to `BCR` "between blocks" cannot be observed. That also makes
`DPCR` priority unobservable - no two channels hold the bus at the same time -
so `dma_run_pending` keeps draining the pending mask in channel order and the
design records priority arbitration as a non-goal instead of adding an ordering
that nothing can observe.

*Risk:* a title that reads `D3_MADR`/`D4_MADR` after a burst transfer now sees
the start address, which is what hardware does. The existing CD-ROM DMA test
asserts that `MADR` advanced; it must be updated to the documented behavior.

### Timer `INTF` is a latch set by a mode write

`TimerChannel::intf` becomes the readable latch instead of mirroring the
written bit 10:

- `write_mode` sets `intf = true` (no request) and keeps the rest of the mode
  bits.
- Pulse mode (`LEVL=0`): a request sets `irq_line` and clears `intf`; `intf`
  returns to one at the next `timers_step` call, so a read in between sees the
  documented brief low pulse. One-shot suppression still uses `one_shot_done`.
- Toggle mode (`LEVL=1`): a request inverts `intf` and raises `irq_line` when it
  becomes zero. Starting from one, the first request fires; one-shot leaves
  `intf` at zero and suppresses further requests.

This fixes the two observable bugs: a toggle timer written without bit 10 in
the mode word currently swallows its first request, and one-shot toggle mode
never fires at all.

### GATF/GATM uses the GPU's event counters

Add `vblank_count` to `Gpu`, incremented in `gpu_advance_scanline` where
`vblank_started` is computed. `machine.cpp` tracks a cursor the same way it
tracks `hblank_cursor` and passes both deltas into `timers_step`.

Per channel with `GATF` set:

- Timer 0: `GATM=1` resets the counter at each hblank; `GATM=3` holds the
  counter at zero until the first hblank, then free-runs.
- Timer 1: same with vblank.
- Timer 2: `GATM` 0 and 3 stop the counter; 1 and 2 free-run.

`GATM` 0 and 2 (pause during blanking, and reset plus pause outside blanking)
need the duration of the blanking window. The GPU clock only signals the
scanline edge, so implementing them would mean adding a dot-position query to
the GPU. No title in the boot set uses them; they stay unimplemented and are
listed under accuracy instead of being approximated in a way that would be
wrong by most of a scanline.

**Timing and accuracy.** An hblank or vblank event lands on a batch boundary of
at most `MACHINE_DEVICE_BATCH_CYCLES` (32) cycles, so a `GATM` reset can be up
to 32 cycles late. That is below one scanline (2152.5 NTSC half-cycles) and
consistent with the existing timer batching.

## Risks / Trade-offs

- **Locked I/O ranges can turn a tolerated access into a crash.** Some
  homebrew or unusual code pokes gaps that retail hardware faults on. The task
  gates the change on the boot/game set; if a title regresses, keep that range
  tolerant and record it.
- **Latching `I_STAT` changes CD-ROM/GPU interrupt timing.** Software that
  relied on the emulator's automatic clear now has to acknowledge. The
  documented order does; the BIOS and the boot set are the check.
- **`GATM` changes can alter BIOS waits.** The shell's timer writes
  (`MODE=0x148`) have `GATF=0`, so the sync path is inert for them. The intro
  and the timer probe are the regression checks.
- **SIO1 can mask a real device model.** Reporting an always-ready transmitter
  is correct for a console with nothing plugged into the serial port; a future
  link-cable feature would replace the stub, not extend it.
- **DMA `MADR`/`BCR` changes are visible to software.** They match
  `dmachannels.md`; the CD-ROM DMA test's `MADR` assertion is the known update.

## Deferred / Recorded Limitations

- `GATM` 0 and 2 need an hblank window; the GPU would have to expose a dot
  position before they can be modelled.
- DMA priority arbitration, chopping, slice interrupts, and DREQ pacing are
  unobservable while transfers run atomically.
- The write queue, expansion-region window sizes, and `DEV0`/`DEV8` relocation
  stay unimplemented.
- `SPU` IRQ9, the controller lightpen source 10, and the scratchpad d-cache mode
  are outside this change.

## Migration Plan

No data or saved-state format changes. All state stays in `Machine` and its
existing arena allocations; `Sio1` is a plain member and `Gpu` gains one
counter. Rollback is a commit revert; the spec deltas describe the reverted
behavior and must be reverted with it.

## Open Questions

- Whether any title in the boot set depends on the pre-latch `I_STAT` behavior.
  The task verifies the boot set before the change is archived.
- Whether the SIO1 internal register's byte-swap/trim is worth modelling. No
  known software reads it.
