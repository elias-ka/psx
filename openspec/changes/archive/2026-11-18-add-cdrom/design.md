# Design

## Context

See `proposal.md` - Why. The current state that shapes this design:

- `0x1F801800..0x1F801803` is inside the `0x1F801000..0x1F801FFF` region served
  by `machine_io_read/write` (`src/v2/machine.cpp`). SIO0 set the precedent:
  intercept the range inside that handler, because a second overlapping region
  would be shadowed by `find_region` order.
- `dispatch_write` (`src/v2/bus.cpp`) sends on-die stores as
  `write(ctx, offset, value << ((paddr & 3) * 8), 4)`. The original width is
  discarded, so `cdrom_write` must recover the lane from the address. Reads
  arrive with their real width.
- `machine_step` advances devices by `MACHINE_CPU_CYCLES_PER_STEP` (3 cycles)
  before refreshing `CAUSE`. `dma_run_pending` runs immediately after
  `cpu_step`, before the device steps.
- `interrupts.h` defines sources 0, 1, and 3 through 7; source 2 (CD-ROM) and
  source 9 (SPU) are absent. `dma.h` defines channels 2 and 6 only.
- There is no SPU, MDEC, or audio backend in `src/v2`. `audio` is not linked in
  `frontend_sdl.cpp`.
- `MachineConfig` carries the BIOS, the pad callback, and nothing else.

Hardware references:

- `ps1_docs/cdr/cdromdrive-overview.md` - chip split, command path, causes.
- `ps1_docs/cdr/cdromdrive.md` - registers, command list, responses, timings,
  filtering rules, status bits.
- `ps1_docs/cdr/cdromformat.md` - system area, ISO9660, raw sector layout.
- `ps1_docs/kernelbios/cdrom-functions.md` - what the BIOS kernel driver does.

## Goals / Non-Goals

**Goals:**

- Let the real BIOS kernel initialize the drive, read the TOC, seek, read
  sectors through DMA channel 3, and boot a retail disc's executable.
- Keep command/response ordering faithful enough that the kernel's IRQ handler
  cannot lose a completion or deadlock waiting for one.
- Keep the device inert when no image is attached, so existing runs do not
  change.
- Load a 700 MB image without copying it into the persistent arena.

**Non-Goals:**

- Audio. CD-DA and XA-ADPCM are not decoded; real-time XA sectors are consumed
  without host delivery, exactly as the documented filtering rules require.
- MDEC, Video CD, secret unlock, LibCrypt, `GetQ`, `ReadTOC`, `SetSession`.
- Lid/eject events, disc swapping, multi-session discs, subchannel files.
- Exact pickup, seek, spin-up, and buffer-overrun timing.
- Game-specific workarounds. A retail image is the first runtime client and
  will drive follow-up changes (minimal SPU, then MDEC).

## Decisions

### Split media from device

`disc.h/.cpp` owns the image: file mapping, cue parsing, track table, MSF,
sector extraction, subchannel generation, and region detection. `cdrom.h/.cpp`
owns the host interface and command engine and calls the disc for data.

Alternative considered: one module. Rejected because the disc layer is pure data
that `psx2_test` can exercise without a machine, while the controller needs the
machine's IRQ and DMA plumbing.

### Map image files read-only instead of loading them into the arena

`base.h` gains a small `FileMap { void* handle; u8 const* data; uz size; }` and
`file_map`/`file_unmap`. `win32_base.cpp` and `posix_base.cpp` implement them
with the OS mapping API, keeping OS headers out of the core.

Alternative considered: `file_read` into the persistent arena. Rejected: a
700 MB image would commit 700 MB and inflate the 64 MB arena reserve.
Alternative considered: per-sector `fread` with a cache. Rejected: more state
and host I/O in the read path, for no benefit over a mapping.

`Disc` stores up to `DISC_MAX_FILES` (8) mappings and up to
`DISC_MAX_TRACKS` (99) tracks. The mappings are not arena memory; they live
until process exit and are unmapped in `main` after `arena_destroy`. This is a
deliberate exception to the arena rule and is recorded here as required.

### Cause queue, not instant responses

The controller keeps one visible cause and a small FIFO of pending causes, and
only takes a new command when no cause is visible. This mirrors the HC05 rule
(`cdromdrive.md`, "Command path"): a second response waits for the CPU to clear
the first, and a command written while a cause is set is held, not dropped.

```
COMMAND write -> busy = true, latch command
cdrom_step:
   if busy && visible cause == 0:
       consume params, execute, fill result
       busy = false
       post ack (or error)
post(cause): visible == 0 ? visible = cause : queue
HCLRCTL clear: visible = 0; promote queued cause
IRQ2 = (visible_cause & hintmsk) != 0   // level, synced in machine_step
```

Posting the acknowledge and the completion instantly would make the kernel clear
the acknowledge and never see the completion, so `CdRead` would hang. The queue
is the minimum that avoids that.

The command is executed in `cdrom_step` rather than inside the store handler so
`BUSYSTS` is observable for at least one step and no IRQ state changes
mid-instruction. The real pickup delay is ~500 us (`cdromdrive.md` "Response
Timings"); three cycles is used instead because the kernel waits for the cause,
not for a duration.

### One read clock, newest-sector delivery

`ReadN`/`ReadS` set a countdown of `CDROM_SECTOR_CYCLES` (451584 at single
speed, 225792 at double) and decode one sector per expiry. A data-ready cause is
posted only when no data-ready is already visible; sectors decoded while one is
pending are skipped and the newest is the one delivered. This is the documented
two-slot behaviour (`cdromdrive.md`, "CDROM Incoming Data / Buffer Overrun
Timings") and avoids an unbounded sector queue.

The status byte follows the documented transitions: seeking (bit 6) while a
seek is in progress, reading (bit 5) while a read is active, and one of them at
a time. This matters because software such as Gran Turismo 1 waits for the read
bit rather than for the seek bit to clear.

### Data window is built on demand

The sector is read into a 2340-byte buffer when the data-ready cause is posted.
`HCHPCTL.BFRD` marks the buffer prepared; `DRQSTS` is set while bytes remain;
`RDDATA` returns bytes in 2048- or 2340-byte form per `Setmode` bit 5 and clears
`DRQSTS` at the end. A 32-bit read returns four successive bytes, which is what
DMA channel 3 consumes.

Sector sources:

- 2352-byte BIN: the raw sector is copied; the 2048 window starts at 24 for
  Mode 2 Form 1 and 16 for Mode 1.
- 2048-byte ISO: the sector is synthesized as Mode 2 Form 1 with a header built
  from the LBA, the data at offset 24, and zero subheader and ECC bytes. This
  keeps one internal representation for both formats.

### XA filtering without an SPU

The documented delivery rules are implemented as rejection tests, not as audio:

- If `Setmode` bit 6 is set and the sector is a Mode 2 real-time audio sector,
  it is consumed with no host cause.
- If `Setmode` bit 3 is set, real-time audio sectors whose file or channel
  differs from `Setfilter` are dropped.
- Everything else produces a data-ready cause.

This prevents a streaming game from receiving interrupts it does not expect
while audio stays silent.

### DMA channel 3 as a device source

`DMA_CHANNEL_CDROM = 3` is added next to the GPU and OTC constants.
`dma_write` marks the channel pending on a start, and `dma_run_pending`
dispatches `dma_run_cdrom`, which takes words from `cdrom_read_word`, writes
them to RAM, and finishes through `dma_finish_channel` so the existing `DICR`
rules and deferred interrupt apply.

The kernel starts CD DMA in manual sync mode with `BCR` low 16 as the word
count (`cdromdrive.md`, "ReadN" example). Request mode is also accepted as
block size times block count. If the data window is empty, the transfer
completes and releases the channel rather than leaving it busy; that is recorded
as a diagnostic rather than a bus error because it usually means software
started DMA before a sector was prepared.

### Empty drive is inert

`MachineConfig` gains an optional `Disc`. When no image is attached,
`machine_io_read` returns zero for `0x1F801800..0x1F801803`, writes are ignored,
`cdrom_step` does nothing, and IRQ2 is never asserted. This preserves the BIOS,
CPU, and GPU suites exactly and makes `--cd` the only switch that changes
compatibility risk.

### Register handling details

- Bank is the low two bits of a write to `0x1F801800`; the register reads back
  the current bank. A 32-bit read of the bank byte replicates `HSTS` in all
  lanes because the BIU auto-increment is off (`cdromdrive.md`, "Misc").
- `HINTSTS` and `HINTMSK` read bits 5-7 as one.
- `RESULT` reads return queued bytes and zero afterwards.
- `HCLRCTL`: bits 0-4 clear causes, bit 6 clears the parameter FIFO, bit 7
  resets the decoder. Reset returns to bank 0 with empty FIFOs, a cleared
  `HINTMSK`, no visible cause, and no active read; the disc stays mounted.
- The parameter FIFO holds 16 bytes (`cdromdrive.md` notes the CXD1199 data
  sheet's 8-byte figure is wrong).

### Command set and status

Implemented: `01h`, `02h`, `06h`, `07h`, `08h`, `09h`, `0Ah`, `0Bh`, `0Ch`,
`0Dh`, `0Eh`, `0Fh`, `10h`, `11h`, `13h`, `14h`, `15h`, `16h`, `19h`
(subfunctions `20h`, `21h`, `22h`), `1Ah`, `1Bh`, `1Ch`. Everything else returns
`11h, 40h`.

- `Init` sets `mode = 20h`, starts the motor, aborts reads, and completes.
- `Stop` clears the motor and reading bits and returns the head to track 1.
- `Pause` stops reading and keeps the motor on.
- `Getparam` returns status, mode, `00h`, filter file, filter channel.
- `GetID` returns status `02h`, flags `00h`, type `20h`, ATIP `00h`, and the
  SCEx string for the disc's region.
- `Test 20h` reports `95h, 07h, 24h, C1h` (late-PU-8 vC1), matching a
  SCPH-1001-era drive. This is a tunable constant; it advertises the GetQ
  capability that is not implemented, and a game that calls GetQ will get the
  documented error.
- `Test 21h` reports the door closed and the head at POS0 when stopped.
- `Test 22h` reports `for U/C` by default.
- `GetTN`/`GetTD` come from the track table; `GetlocL` from the last decoded
  sector; `GetlocP` from generated subchannel Q.
- `SeekL`/`SeekP` use a fixed `CDROM_SEEK_CYCLES` (30000) rather than a
  distance model; a target at or beyond the lead-out is a seek error.

### Region and license

The disc reads sector 4's line 2 at offset `20h` (`cdromformat.md`, "System
Area"). `Amer` means America, `Euro` Europe, `Inc.` Japan. A plain ISO without
a system area falls back to America, because the only BIOS in the repo is
`SCPH1001.BIN`. `GetID` maps the region to `SCEA`/`SCEE`/`SCEI`.

The SCEx string normally comes from the lead-in wobble and is not present in a
BIN dump, so the controller synthesizes it. That is the same choice emulators
make to represent a licensed disc; it is recorded because it is an
approximation of a physical signal.

### Tracing

`--trace-cd` sets a flag on `Cdrom`. The trace prints command bytes, parameters,
response bytes, sector LBAs, and DMA word counts with `std::print`. It is a cold
path used for bring-up and stays out of normal runs.

## Data layout

```
// disc.h
enum class DiscRegion : u8 { America, Europe, Japan };

struct DiscFile {
    void* handle;           // mapping handle, not arena memory
    u8 const* data;
    uz size;
};

struct DiscTrack {
    u32 index0_lba;         // pregap start
    u32 start_lba;          // INDEX 01
    u32 end_lba;            // exclusive
    u32 file_offset;        // byte offset of INDEX 01, for raw images
    u8 number;
    u8 mode;                // 0 audio, 1 Mode 1, 2 Mode 2
    u8 file_index;
};

struct Disc {
    DiscFile files[DISC_MAX_FILES];
    iz file_count;
    DiscTrack tracks[DISC_MAX_TRACKS];
    iz track_count;
    u32 lead_out_lba;
    DiscRegion region;
    bool present;
};

// cdrom.h
enum : u8 {
    CDROM_CAUSE_NONE = 0, CDROM_CAUSE_DATA = 1, CDROM_CAUSE_COMPLETE = 2,
    CDROM_CAUSE_ACK = 3, CDROM_CAUSE_END = 4, CDROM_CAUSE_ERROR = 5,
};

struct Cdrom {
    Disc disc;
    u8 bank;
    u8 command;
    bool busy;
    u8 param[16]; u8 param_count;
    u8 result[16]; u8 result_count; u8 result_read;
    u8 cause;                      // visible cause
    CdromResponse pending[8]; u8 pending_count; u32 promote_timer;
    u8 hintmsk;
    u8 hchpctl;
    u8 mode, filter_file, filter_channel;
    u8 stat;
    u32 target_lba;
    u32 position_lba;
    u32 last_data_lba;
    u8 data[CDROM_DATA_SIZE];      // 2340 bytes
    u16 data_len; u16 data_pos;
    bool data_pending; bool data_request;
    bool reading, seeking, playing, motor_on;
    bool position_valid; bool read_after_seek; bool irq_line;
    u32 sector_timer;
    u32 seek_timer;
    bool trace;
};
```

`Machine` embeds `Cdrom` by value; `machine_create` copies the `Disc` from
`MachineConfig`. No device allocates while the machine runs.

## Deviations and findings from bring-up

- **The result FIFO survives an acknowledge.** libpsn00b's interrupt handler
  clears the cause through `HCLRCTL` before the foreground reads `RESULT`, so
  draining the FIFO on the acknowledge loses every response. The controller now
  keeps the bytes readable and postpones a queued response by
  `CDROM_PROMOTE_CYCLES` (2000), which also matches the HC05's main-loop gap.
- **IRQ2 re-latches on an `I_STAT` acknowledge.** The line is a level from
  `HINTSTS`, but the interrupt controller's `I_STAT` is edge-latched. The kernel
  acknowledges `I_STAT` before clearing `HINTSTS`, so
  `machine_interrupts_write` re-raises source 2 while `cdrom_irq_level` is high.
  Without this, the completion after an acknowledge was never delivered.
- **`ReadN`/`ReadS` seek implicitly.** The command acknowledges with the seeking
  bit, the seek completes after `CDROM_SEEK_CYCLES` without a completion cause,
  and the first data-ready follows. This matches the documented status
  transitions and the read-bit check used by some games.
- **`GetlocL` needs a position-valid flag.** After `Init` or reset no sector has
  been decoded, so `GetlocL` returns the invalid-data error until a seek or read
  establishes a position.
- **The 30000-cycle seek is shorter than hardware.** The JaCzekanski `getloc`
  ROM waits 1,000,000 nops and then expects the seeking bit; that check is not a
  target. Games that wait for the read bit or the completion interrupt are not
  affected.
- **`GetlocP` returns 8 bytes.** libpsn00b's `getloc` ROM reads 7, so its
  absolute frame is truncated when run against this device. The trace shows the
  8-byte response (`01 01 rr rr rr aa aa aa`); this is a library-side length
  choice, not a controller error.
- **`GetTN` track 14 is `14h` in BCD.** The original delta spec said `0Eh`; the
  test and the spec are corrected.
- **The no-disc `GetID` scenario was removed from the delta.** With no image the
  device is inert, so the command cannot run; the requirement now covers only a
  mounted disc.
- **The BIOS reaches CD init but not a full disc boot in this environment.** A
  headless run with a blank ISO takes roughly 40 s of wall time to reach
  `Test 20h`, consistent with the pre-existing VBlank-gated shell timing. A
  retail image is still needed to verify the full boot milestone.

## Risks / Trade-offs

- **BIOS boot regression when a disc is attached** -> task 5.4 mounts a retail
  disc and verifies the boot still reaches the sideload hook; if a disc changes
  the path, the fallback is to document disc-boot-only runs and load the EXE
  from the disc.
- **A game stalls at its own init (likely SPU DMA)** -> the trace identifies the
  missing subsystem; the follow-up change is a minimal SPU stub (registers, SPU
  RAM, DMA4, IRQ9, `SPUSTAT` transfer busy), not audio synthesis.
- **Sector pacing is faster than the kernel expects** -> 451584 cycles is the
  documented rate; only a cycle-accurate observer can tell. Games that stream
  XA see no host interrupts for those sectors by design.
- **DMA3 started before a sector is prepared** -> the transfer completes with a
  diagnostic instead of wedging; the kernel's order (BFRD, then DMA) is the
  normal path.
- **Cue parsing edge cases** (INDEX 00 pregaps, multi-file cues, mixed modes)
  -> the parser rejects unsupported modes and the track table is unit-tested
  with synthetic cue text.
- **GetlocP is synthesized** -> relative MSF is derived from the track table, not
  from disc subchannel data; fine for position display and not for LibCrypt.
- **Region default is America** -> matches the repo's SCPH1001 BIOS; a PAL BIOS
  would need a configuration knob, recorded as a follow-up rather than built
  speculatively.
- **Mapped files outlive the arena** -> deliberate; unmapped after
  `arena_destroy` in `main`.

## Migration Plan

No stored data or external protocol changes. `MachineConfig` gains an optional
disc, `main` gains `--cd` and `--trace-cd`, and the CPU/GPU/PeterLemon runners
pass no disc and therefore keep the inert device. Rollback is removing the CD
interception, which returns the registers to plain `io_regs` storage.

## Open Questions

None blocking. Controller version, region default, and game-specific quirks are
tunable constants that the first retail image will settle.
