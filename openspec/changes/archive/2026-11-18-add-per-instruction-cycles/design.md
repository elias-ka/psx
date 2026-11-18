# Design

## Context

See `proposal.md` - Why. The current timing model is one constant:

- `MACHINE_CPU_CYCLES_PER_STEP = 3` (`src/v2/machine.h`) is added to the GPU,
  timers, SIO0, CD-ROM, and DMA on every step, regardless of the instruction.
- `cpu_step` returns `retired`, but no caller uses the value.
- `dma_tick` decrements its deferred interrupt by the same constant.
- The devices already accept a cycle count: `gpu_step`, `timers_step`,
  `sio0_step`, and `cdrom_step`.

The archived SCE-logo investigation measured the effect: 188,702 instructions
per field, a `VSync: timeout`, and a shell that stops in state 25. A temporary
1-cycle step produced 566,107 instructions per field and moved the splash
failure earlier. Neither constant is the hardware ratio.

Reference material:

- `ps1_docs/cpu/cpuspecifications.md` - load costs, load shadow, multiply and
  divide latency, COP2 delays.
- `ps1_docs/system/memorymap.md` - i-cache regions, scratchpad, access modes.
- `ps1_docs/gpu/timings.md` and `ps1_docs/system/interrupts.md` - field and
  VBlank timing.
- `openspec/changes/archive/2026-11-16-investigate-bios-sce-logo/design.md` -
  the field trace and the per-instruction fix direction.

## Goals / Non-Goals

**Goals:**

- Advance devices by the cycles the instruction actually consumed.
- Model the documented differences between ALU, loads, multiply/divide, GTE
  commands, and cached versus uncached instruction fetch.
- Keep the device APIs and the hot path cheap.
- Reach the BIOS disc loader so `--cd` alone can start a retail executable.

**Non-Goals:**

- SCE logo visual composition, palette phase, and display snapshot. Those stay
  in a separate presentation change.
- Exact i-cache refill, DRAM refresh stalls, write-queue stalls, COP0/COP2
  register-write delays, and the measured load-shadow overlap.
- SPU, MDEC, game-specific fixes, and any further CD-ROM command/IRQ work.
- Emulator-side boot hooks. The real BIOS loader runs.

## Decisions

### The CPU reports cycles and the machine consumes them

`cpu_step` SHALL return the cycles the instruction consumed. `machine_step`
SHALL pass that count to every device and return the same count; the old
`retired` return was unused by callers. `MACHINE_CPU_CYCLES_PER_STEP` is
removed.

```
machine_step:
    cycles = cpu_step(cpu, bus)       // 1..NN, including access and latency
    dma_run_pending(machine)
    gpu_step(gpu, cycles)
    timers_step(timers, cycles, hblank_ticks)
    sio0_step(sio0, cycles)
    dma_tick(machine, cycles)
    cdrom_step(cdrom, cycles)
    ...
```

Alternative considered: keep a fixed step and scale the constant. Rejected
because the archived 3-cycle and 1-cycle experiments show the ratio, not a
single scalar, is the problem.

### Access costs come from a page-cost table

`Bus` gains a `u8* page_cycles` table indexed like the existing 64 KiB page
tables, filled when regions are registered. `bus_data_cycles(bus, addr)` is one
load from that table. The default costs:

```
scratchpad            1 cycle
on-die I/O            5 cycles
main RAM              7 cycles
BIOS ROM             27 cycles (33 when the CD-ROM timing configuration is set)
other/expansion       5 or 7 cycles, matching the region
```

The BIOS writes `COM_DELAY` at `0x1F801020`; `machine_io_write` records the
configured value and updates the bus's BIOS cost to 33 when the CD-ROM timing is
active, 27 otherwise.

A load's instruction cost is the region figure from the doc, which already
includes the one-cycle issue. A store costs one cycle because stores go through
the write queue. The measured load-shadow overlap is not modeled: a load costs
its full access time, which is conservative and slightly slows tight load
loops, but preserves the important ratio between ALU and memory work.

Alternative considered: per-opcode tables generated from a script. Rejected for
the first cut; there is no generated timing source in the repo, and the doc's
region costs cover the boot-sensitive cases.

### Cached and uncached instruction fetch

Instruction fetch costs one cycle for KUSEG and KSEG0 addresses. A fetch through
KSEG1 costs its region's access cost, so the BIOS reset path starts at 27 cycles
per word until it jumps to cached RAM. The i-cache line fill and valid-bit
behavior documented in `memorymap.md` is not modeled; the simplified model has
no refill stalls and therefore never overstates cached code.

The instruction cost is:

```
fetch = is_cached(pc) ? 1 : bus_data_cycles(bus, pc)
instruction = fetch + (is_load ? data_cost - 1 : 0) + latency
```

For a cached RAM load this is `1 + 7 - 1 = 7`; for a cached ALU instruction it
is 1; for an uncached BIOS instruction it is 27. This matches the figures in
`cpuspecifications.md` for the cases the boot path depends on.

### A pending load completes before exception handling

The first implementation dropped a load that was still in its delay slot when an
interrupt arrived: `cpu_step` checked for interrupts before applying the pending
load, and `take_exception` cleared it. `ps1_docs/cpu/cpuspecifications.md`
("Caution - Load Delay") says the opposite: the load completes during IRQ
handling, so the handler saves the new value and the re-executed delay slot sees
it.

`take_exception` now writes the pending load's value before it changes `EPC` or
`SR`. A load that faults never sets `pending_load`, so a faulting load still
leaves its destination untouched.

This mattered in practice: with per-instruction timing the first VBlank interrupt
in the `cop` ROM landed between `lw ra, 0x14(sp)` and the standalone `addiu sp`
at `0x00004128` in the kernel's low-RAM copy, the dropped load restored a stale
return address, and `ReturnFromException` jumped into stack data. The CPU suite
failed until the load was completed.

### Multiply and divide use an absolute ready time

`Cpu` keeps an absolute `cycles_total` counter and a `muldiv_ready` time.

- `mult`/`multu` set `ready = cycles_total + cycles + {6,9,13}` from the magnitude of `rs`.
- `div`/`divu` set `ready = cycles_total + cycles + 36`.
- `mflo`/`mfhi` add `max(0, ready - cycles_total)` to the instruction.
- A new multiply or divide overwrites `ready`; `mthi`/`mtlo` abort it.

Absolute time avoids a per-step countdown and handles variable instruction
costs naturally.

### GTE latencies are command costs

The existing GTE functions stay synchronous. The COP2 handler looks up the
documented command cost and adds it to the instruction's cycles. Loads and
stores to COP2 data registers keep the one-cycle issue; the 2..3 cycle write
delay is not modeled.

### DMA and device time

`dma_tick(Machine*, u32 cycles)` takes the instruction's cycles instead of the
constant. The transfer-duration model (`words + 64` cycles) and the deferred
interrupt stay as they are. The handler-return requirement is re-verified; if
the larger per-instruction costs expire the delay inside a handler, the minimum
deferral is raised and recorded rather than changing the rule.

`gpu_step`, `timers_step`, `sio0_step`, and `cdrom_step` keep their signatures;
only the argument changes. HBlank ticks continue to come from the GPU's counter
difference.

### Boot verification is observable

After the timing model lands, run:

```sh
psx2 roms/SCPH1001.BIN --cd "<retail>.cue" --trace-cd
```

The trace must reach the BIOS disc loader: `GetID`, `GetTN`, `Setloc`, and
`ReadN`, followed by the game's own executable. `--exe` remains a test-only
shortcut and must not be used for the milestone.

If the shell still stops at the SCE logo, record the remaining state and field
trace and treat the visual composition as the follow-up presentation change;
do not add a boot hook or a game-specific patch.

## Field duration

`test_machine_cycles` advances NOPs until one NTSC field completes and expects
the documented field length rather than the rounded product in the task text:
263 lines of 2152.5 CPU cycles is 566,108 cycles, not 564,480 (which assumes 263
lines of exactly 2152). `GPU_NTSC_LINE_HALF_CYCLES = 4305` already carried the
half-cycle, so the test pins `(263 * 4305 + 1) / 2 = 566,108`.

## Data layout

```
struct Cpu {
    ...
    u32 cycles;          // cycles consumed by the instruction in flight
    u64 cycles_total;    // absolute instruction time
    u64 muldiv_ready;    // absolute time the HI/LO result is ready
};

struct Bus {
    ...
    u8* page_cycles;     // 64 KiB page cost table
    u8 bios_cycles;      // 27 or 33
};
```

The page-cost table is allocated from the persistent arena in `bus_init`; nothing
allocates while the machine runs.

## Boot results

With the per-instruction model the retail boot advances past the previous stall:

- The BIOS kernel banner, `ResetCallback: _96_remove`, the system-controller
  version, and `PS-X Control PAD Driver Ver 3.0` print, followed by CD
  `Test(20h)` and `Nop` commands with INT3 responses (`--trace-cd`).
- The shell then draws the SCE logo: a VRAM dump shows the "SONY / COMPUTER
  ENTERTAINMENT" logo and the two small logo sprites at the top right of VRAM.
- No `GetID`, `GetTN`, `Setloc`, or `ReadN` is issued. The shell stays in the
  frame loop around `0x8003D6FC..0x8003D710`, which waits on the counter at
  `0x80083C58` (observed values cycle 0/1/2, so frames really do advance), with
  `I_MASK = 0x004D` (VBlank, CD-ROM, DMA) and no CD command pending. The VRAM
  content is the logo.

The remaining blocker is therefore not the CD command set: the shell keeps running
its logo frame loop and never enters the disc-read state, so the command that
would open the disc is never issued. Whatever ends the logo phase (a shell flag,
a timer, or an input state) does not happen yet; that belongs to the deferred
presentation/input work, not to cycle accounting.

## Risks / Trade-offs

- **Performance** -> measured on this machine: `psx2_test_cpu` over
  `roms/tests/cpu_tests.txt` went from 3.35 s to 7.33 s (cop 0.66 -> 1.92,
  code-in-io 0.63 -> 1.85, gte-test-all 2.03 -> 3.58), while the PeterLemon ROM
  manifest went from 12.32 s to 11.10 s. The CPU manifest's extra time is
  concentrated in the shared BIOS boot/TTY phase, which every test in that
  manifest runs; the ROM suite is unchanged within noise. No fixed budget is
  required, but the cost is real and worth watching.
- **Overestimating loads** -> tight load loops run slower than hardware because
  the shadow overlap is skipped; document and revisit if a test depends on it.
- **Uncached BIOS fetch at 27 cycles** -> early boot is slower in wall time but
  more realistic; the instruction budget counts instructions, not cycles, so
  test ROMs still terminate.
- **DMA handler preemption** -> re-run the DMA handler-return test with variable
  cycles; raise the minimum deferral only if the measured handler no longer
  fits.
- **The shell may still stall** -> the cycle model is necessary but not
  sufficient: the shell reaches the SCE logo and stays in its logo frame loop
  without issuing a disc read. The blocker is recorded above; presentation/input
  work stays in the follow-up change.
- **Existing golden tests** -> GPU/PeterLemon manifests use instruction budgets
  and frame scans; re-run all of them because VBlank cadence changes.

## Migration Plan

No stored data or external protocol changes. Rollback is restoring
`MACHINE_CPU_CYCLES_PER_STEP` and the fixed step; the device APIs are unchanged.

## Open Questions

None blocking. Whether the per-instruction model alone reaches the disc loader
is resolved by the boot verification task, not by an unstated assumption.
