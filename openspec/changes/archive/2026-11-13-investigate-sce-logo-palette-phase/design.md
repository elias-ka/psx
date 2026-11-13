# Design

## Context

See `proposal.md` - Why and Investigation Notes. The evidence already isolates
the symptom:

- the wordmark is a flat textured quad (`GP0 0x2C`) using CLUT `0x780C` at VRAM
  `(192, 480)`;
- the shell writes a blue ramp there around 2.6 s, overwrites it with the gold
  ramp around 4.1 s, and draws the wordmark from around 5.1 s;
- the GPU samples and converts the palette exactly as stored, and the color
  paths pass the golden-image tests.

The unknowns are the **ordering trigger** and whether the palette slot is
correct. This design covers the investigation that resolves those, not a fix.

## Reference Sequence

Source: the 1994 SCE logo description at
<https://www.avid.wiki/Sony_Interactive_Entertainment> states that the wordmark
appears in dark blue. No local `ps1_docs/` page describes the intro colors, and
no reference-emulator capture is checked into the repo.

Expected order:

1. the gold diamond and the `S` appear;
2. the wordmark appears while the blue ramp is current at its CLUT address.

Target palette at `(192,480)` when the wordmark is drawn (observed at ~2.6 s):

```text
0x4E51 0x41AB 0x3968 0x3525 0x2480 0x2CE2 0x45CC 0x5693
0x45EE 0x3104 0x3D89 0x4A2F 0x28C1 0x56B5
```

These are blue/blue-gray (`b >= r`), matching the reference description. The
values at the actual draw time (~5.1 s) are the gold ramp:

```text
0x0016 0x0015 0x0016 0x0015 0x0036 ...
```

(`r=22`, `b=0`). The target is the blue slice, with the diamond keeping the gold
ramp.

## Goals / Non-Goals

Goals:

- Determine why the gold ramp is current when the wordmark is drawn.
- Distinguish shell phase/order from palette placement with evidence, not
  guesses.
- Produce a concrete, minimal fix direction for a follow-up change.
- Keep the GPU color path untouched unless the evidence points at it.

Non-Goals:

- Implementing the fix in this change.
- Reverse-engineering BIOS kernel, TCB, scheduler, or CD command/IRQ
  internals. If the investigation needs that depth, stop and record the
  trade-off.
- Replacing the GPU palette/sampling path or adding a BIOS boot/HLE path.

## Decisions

### Trace from the GPU boundary outward

Start with the GPU-visible facts already collected, then add temporary
instrumentation around GP0 uploads, the wordmark draw, VBlank/timer/CD/IRQ
events, and the shell PC. Rationale: the draw command and palette values are
known; the missing piece is *which event makes the gold ramp current before the
draw*.

Alternative considered: disassemble the shell's logo routine first. Rejected as
the first step because it is a large detour and the GPU trace already narrows the
question to ordering.

### Establish the expected sequence from a reference

Document the expected order (blue ramp current when the wordmark is drawn, gold
ramp for the diamond) from the hardware reference and, if available, a capture
from another emulator. This gives a target to compare the trace against instead
of inferring intent from the shell.

### Correlate four event streams

Record, with timestamps:

1. palette ramp uploads and their destination addresses;
2. the wordmark draw command;
3. VBlank/IRQ0, timers, and CD activity;
4. the shell PC around the phase wait.

The decisive signal is which event immediately precedes the gold ramp and
whether the wordmark draw is late relative to the blue ramp.

### Decision gate with two fix directions

- If the ordering depends on a missing or mistimed high-level event (VBlank
  count, timer, CD), the fix belongs in that event, not in the GPU.
- If the gold ramp is written to the wrong VRAM slot or the CLUT decode is
  wrong, the fix belongs in the GPU upload/CLUT path.

Do not special-case the intro, and do not change the GPU color conversion while
the evidence still points at ordering.

### Stop rule

If resolving the trigger requires deep BIOS kernel/CD protocol emulation, stop,
record the finding and the trade-off, and leave the intro as a known limitation.
That is consistent with the project's high-level emulation scope.

## Findings

### Classification: phase/ordering

Three windowed traces produced identical emulated steps:

```text
blue ramp   (192,480) = 0x4E51   step 27,497,247   pc=80050744
gold ramp   (192,480) = 0x0016   step 42,278,866   pc=80050B7C   (79 VBlanks later)
wordmark    CLUT 0x780C/0x7810/0x7814              step 51,713,991   pc=80050B7C
                                                                    (50 VBlanks later)
```

The gold ramp is written by the shell's palette-strip upload (upload
`pc=8005070C`, change `pc=80050B7C`) immediately after a VBlank. The wordmark
quads sample CLUTs `0x780C`/`0x7810`/`0x7814`, which decode to
`(192,480)`/`(256,480)`/`(320,480)`, and those addresses hold the gold ramp at
draw time.

### The wait loop reads Timer1

The shell spins at `0x80059D84..0x80059DA8`:

```asm
80059d94  lw   t4, 0(a1)        ; a1 = 0x1F801110, Timer1 counter
80059d9c  xor  t5, v1, t4
80059da0  and  t6, t5, v0
80059da4  beq  t6, zero, 80059d94
```

Every trace read of `0x1F801110` returns `0`. Timer1 is not emulated, so the
wait is skipped or resolved at the wrong moment. The effect is visible in the
ordering: the shell recolors the wordmark palettes gold and then draws the
wordmark 50 fields later, instead of drawing it while the blue ramp is current.

### Palette placement is ruled out

- `CLUT=0x780C` decodes to `(192,480)`; that exact address held `0x4E51`
  (blue) at step 27,497,247 and `0x0016` (gold) at step 42,278,866.
- The GPU sampled exactly the values present; there is no off-by-N or channel
  conversion error.
- The blue slices were uploaded with the wordmark textures at 2.4-3.3 s, so the
  same addresses are the intended wordmark palettes.

### Fix direction

Add a minimal Timer1 counter at `0x1F801110`
(`ps1_docs/system/timers.md`), clocked from the system clock, so the shell's
wait advances at the intended rate. The follow-up change would touch:

- `src/v2/machine.cpp` or a small timer module for the `0x1F801100` region;
- `machine_step` to advance the counter from the emulated cycle budget;
- verification that the wordmark draws during the blue ramp, the diamond stays
  gold, and the GPU/PeterLemon manifests still pass.

If the timer alone does not restore the order and the shell needs kernel or
CD events, apply the stop rule and record the limitation instead of expanding
into BIOS internals.

## Risks / Trade-offs

- **Temporary tracing perturbs timing** -> keep samples read-only and remove all
  instrumentation before archiving.
- **Sampling can miss short-lived commands** -> read the whole GPU state in one
  copy and repeat the trace across several frames.
- **The shell is a rabbit hole** -> apply the stop rule; the goal is a supported
  fix direction, not a BIOS reimplementation.
- **A timing fix can affect other ROMs** -> any follow-up fix must rerun the GPU
  and PeterLemon manifests.

## Migration Plan

No data or code migration. Investigation artifacts are temporary and removed
before the change is archived.

## Open Questions

- Whether the blue ramp is the wordmark palette or a shared background gradient
  is resolved by the trace, so it is an investigation target, not a deferral.
