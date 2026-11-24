# Design

## Context

See `proposal.md` for motivation. The existing evidence:

- The CD log ends with a successful `Pause` after reading `DRA.BIN` and
  `F_MAP.BIN`; no XA sectors or the large XA stream are touched.
- A GPU trace at field 400 contains no commands, and the VRAM dump is entirely
  zero, so the game has stopped drawing.
- SotN's `sim:` probe is a known retail quirk
  (`ps1_docs/kernelbios/more-internal-functions.md`), not the stall.
- The current CLI cannot see register-level polls or where the CPU is spinning.

## Goals / Non-Goals

**Goals:**

- Capture, for one field, which device registers the game accesses and from
  which PC.
- Show the hottest block-entry PCs for that field so a polling loop is obvious.
- Keep the trace off by default and out of the normal hot path.

**Non-Goals:**

- Diagnosing or fixing the stall in this change.
- Instruction-level tracing, a general profiler, or a debugger UI.
- Changing emulated behavior, timing, or the specs.

## Decisions

### Reuse `--trace-field` as the one-field window

`--trace-dev PATH` records only the field named by the existing
`--trace-field`. One field is enough for a polling loop and bounds the file to
a manageable size. The trace starts when `gpu.field_index` reaches that field
and ends when it advances.

Alternative considered: capture continuously into a ring buffer. It requires
deciding when to stop and produces far more data than needed. Rejected.

### Hook the machine device callbacks, not the bus

The trace lives in `Machine` as a `TraceDev*` that is null in normal runs. The
`machine_io_read/write` wrapper logs CD-ROM, SIO0, timer, interrupt, and generic
I/O accesses. The SPU, MDEC, and DMA callbacks change from a device pointer to
the machine pointer so the same helper can see the current PC and cycle. The
device function still receives its own state.

The null check is one branch at a register access, never in the CPU or GPU
inner loops. Register accesses are not hot enough to matter even while tracing.

Alternative considered: hook `bus_read32/bus_write32` globally. That covers
every access but puts a branch in the hottest path and makes region naming
harder. Rejected.

### Sample block-entry PCs into a small hash table

`machine_run` already stops at each device deadline. When the trace is active,
it records `machine->cpu.pc` at the top of that loop — at most every
`MACHINE_DEVICE_BATCH_CYCLES` (32 cycles) — into a fixed open-addressed table
(4096 slots) and into a short ring of the last 64 entries. When the field ends,
the file gets the top 16 PCs by count and the last 64 in order. A polling loop
branches, so it appears as repeated PCs; no per-instruction sampling is needed.
Sampling at the deadline boundary rather than inside the CPU block loop keeps
the trace out of the CPU hot path.

Alternative considered: log every block PC as a line. It buries the device log
in noise. Rejected.

### Trace state lives with the run and is worker-owned

`TraceDev` is created in `run`, assigned to `machine->trace_dev` before the
worker starts, and cleared after the join. The device callbacks, `machine_run`,
and the field-end dump all execute on the emulation thread, so no locking is
needed. The main thread opens the file and prints the summary after the join.

If opening the file fails, the run reports the path and exits rather than
silently tracing to nowhere.

### Log format

One line per access:

```
field cycle pc r|w region offset value
```

`region` is a short name (`cd`, `spu`, `mdec`, `dma`, `sio`, `timer`, `irq`,
`io`). The cycle is `cpu.cycles_total`. Reads log the returned value, writes log
the written value, and the field-end section lists the hot and last PCs. The
file is capped (for example 200,000 access lines) so a busy field cannot fill
the disk; hitting the cap is recorded.

## Data Layout and Lifetime

- `TraceDev` is a stack local in `run`; it holds the file handle, field index,
  counters, the 4096-entry PC table, and the 64-entry ring.
- `Machine::trace_dev` points at it only during the run.
- No arena allocation and no per-access allocation.
- The file is closed after the worker joins; the summary is printed then.

## Timing and Accuracy

- Tracing is diagnostic and perturbs the traced field; other fields are
  untouched.
- PC sampling is block-granular. A tight loop inside one block is still visible
  as a repeated block-entry PC; instruction-level ordering is not.
- The trace does not change emulated state.

## Risks / Trade-offs

- **The blocking device is not hooked.** → The task list includes the CD-ROM,
  SPU, MDEC, DMA, SIO0, timers, and interrupt registers; add a category if the
  first run is inconclusive.
- **The field is busy and produces a huge file.** → Cap the access lines and
  record that the cap was hit.
- **Hash collisions hide a hot PC.** → A 4096-slot table against a few hundred
  distinct block PCs is ample; the last-PC ring is an independent check.
- **The game stalls before the chosen field.** → Trace an earlier field; the
  change's task records the field used and the finding.
- **The stall disappears under tracing.** → The emulator is deterministic and
  the trace does not change state; timing-only stalls are not expected.

## Migration Plan

1. Add the trace state, flag, and field-end dump.
2. Hook the device callbacks and verify a known access appears.
3. Add the PC histogram and verify it against a known loop.
4. Run SotN and record the blocking PC/register.
5. Capture the follow-up fix; the trace stays as an opt-in diagnostic.

## Open Questions

None that change the approach. The field to trace is chosen from the observed
stall and can be adjusted per run.

## Finding: what SotN actually waits on

Reproduction (from the repository root, with the SCE BIOS at
`roms/SCPH1001.BIN` and the disc cue):

```sh
psx2 --cd "<disc>.cue" --trace-dev out/audio/sotn_dev400.txt --trace-field 400 \
     --no-audio roms/SCPH1001.BIN
```

The same loop was recorded at fields 400, 478, and 1000. Field 400 produced
4274 access lines and 13278 PC samples across 69 distinct PCs.

**Device traffic for the field**

| region | lines | notes |
| --- | --- | --- |
| `timer` | 4239 | reads of offset `010`, i.e. `1F801110` (Timer 1 counter), PC `8001532C`, value changing by one per hblank |
| `irq` | 35 | `I_STAT`/`I_MASK` reads from the BIOS RAM handler at `000025F0` and from `800157F0` |

No CD-ROM, SPU, MDEC, DMA, SIO, or generic I/O access occurs in the field. The
Timer 1 counter increments normally (one tick per scanline), so the device the
game polls is working.

**Hot PCs**

```
80015348 4239   8001A868 4239   80015650 4238
8001A91C  123   8001A880   87   8001A860   77
8001A930   76   80015438   75   8001A928   22
8001A9E0   18   80015308   10
```

**The loop**

`8001A810`–`8001A9E0` is SotN's CD command/init retry path:

- `8001A810` calls `80015308`, a helper that reads Timer 1 through the pointer
  at `8003C2AC` and returns elapsed time; `8001A818` stores `now + 0x3C0` at
  `80039278` and clears the retry counter at `8003927C`.
- The loop calls `80015308` again, compares elapsed time with the deadline,
  increments the retry counter, checks the VSync flag at `8003C2BA`
  (`80015650`), and finally waits for the byte at `80032D80` (`8001A9E0`).
- `80032D80` is a software CD state byte. While the trace was running it never
  became nonzero, so the loop repeated. At `8001A898` the counter is compared
  with `0x3C0000`; at the observed rate (4239 retries per field, ~66 ms) that
  bound is reached after roughly 16 s.

**What happens after the bound**

A 55 s run shows the next CD commands only after that pause: `Init`, `Demute`,
then `Setloc 00:02:16`, `Setmode A0`, `ReadN` and `Pause` cycles that load
`DRA.BIN` and `F_MAP.BIN`, then a large `ReadS` stream at `Setloc 05:10:13`
(LBA 24893) that continues past sector 24932.

So the visible "stall" is not a missing device register and not the `sim:`
probe. The CPU is healthy and the timer works; SotN is spinning in its CD
init/retry path waiting for a completion that never updates `80032D80`, times
out after ~16 s, force-resets the CD subsystem (`8001AB2C`), and then proceeds.
On real hardware the handshake completes immediately, so the ~16 s black pause
is an emulation defect.

**Follow-up**

Capture a separate change to trace the CD completion path during that first
wait: the BIOS IRQ2 handler, SotN's CD callback and the writer of `80032D80`,
and the expected response after the boot `Nop`. The fix belongs in the CD-ROM
completion/IRQ handshake, not in the trace tooling.
