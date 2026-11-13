# Design

## Context

See `proposal.md` - Why. The timer module already counts the system clock,
handles Timer2 `/8`, and exposes target/overflow IRQs. `timers_step` currently
leaves `EXTC=1` channels at zero because the GPU clocks were not available.

The intro investigation found Timer1 configured as `MODE=0x148` (`EXTC=1`,
`ZRET=1`, `REPT=1`) with `COMP=0xFFFF`, and every counter read returning 0.
`ps1_docs/system/timers.md` defines hblank for Timer1 and dotclock for Timer0;
`ps1_docs/gpu/timings.md` gives the line and dotclock rates.

## Goals / Non-Goals

Goals:

- Advance Timer1 from the GPU hblank/scanline clock.
- Advance Timer0 from the GPU dotclock.
- Keep the existing system-clock and Timer2 `/8` behavior.

Non-Goals:

- Cycle-exact hblank/dotclock phase relative to the CPU.
- The documented 1-2 cycle stalls after mode/counter writes and wraps.
- Timer0 dotclock accuracy beyond a high-level ratio; no ROM currently
  exercises it.

## Decisions

### Count hblank events in the GPU

Add `u32 hblank_count` to `Gpu`, incremented in `gpu_advance_scanline` next to
the existing scanline wrap. `machine_step` records the value before `gpu_step`
and passes the delta to `timers_step`.

Alternative considered: change `gpu_step`'s return type to an event bitmask.
Rejected because it ripples through the machine and tests for a value the GPU
already tracks internally.

### Advance timers after the GPU step

Move the `timers_step` call after `gpu_step` so the hblank events produced in
the current step are included. The CPU sees the new counter on its next
instruction, which is sufficient for the shell's polling waits.

Alternative considered: keep the timer step first and pass the previous step's
hblank count. Rejected because it adds a one-step lag for no benefit.

### Timer1 hblank ticks are one per scanline

For `EXTC=1` on Timer1, the tick count is the hblank delta for the step. The
high-level GPU clock advances at most one scanline per machine step, so this is
0 or 1. The timer then runs through the existing compare/overflow/IRQ path.

### Timer0 dotclock uses a rational accumulator

For `EXTC=1` on Timer0, accumulate the dotclock ratio into a per-channel
`ext_accumulator`. The NTSC dotclock (53.2224 MHz) to CPU clock (33.8688 MHz)
ratio is about 1.5715; use `11/7` (1.5714):

```text
ext_accumulator += cycles * 11;
ticks = ext_accumulator / 7;
ext_accumulator %= 7;
```

This is a high-level approximation; the intro does not use Timer0's external
source. Record it as a known accuracy limitation.

### Keep the timer state in Machine

Add `ext_accumulator` to `TimerChannel` and reset it with the rest of the timer
state. No allocations; the timer block remains part of `Machine`.

## Command Dispatcher Finding

The wordmark recolor and draw are entries in the shell's command dispatch list:

```text
0x80050DFC..0x80050F38   dispatcher; index at 0x8008929C, stride 44, wraps at 64
0x80050F18               jalr through the command function pointer
wordmark command         recolors the palette gold, then draws GP0 0x2C
```

The gold wordmark is the command's behavior, not a timer or ordering race. The
blue ramp was set by an earlier command; the wordmark command overwrites it.

## Stop Rule Applied

Reaching the dark-blue wordmark would require mapping the shell command list
and/or the CD/menu phase. That is BIOS shell internals, outside the high-level
scope. The hblank and dotclock sources are correct and stay; the intro color is
recorded as a known limitation.

## Risks / Trade-offs

- **Dotclock approximation** -> small drift against the GPU pixel clock; accept
  for high-level emulation and revisit if a ROM depends on exact Timer0 ticks.
- **Hblank phase** -> a one-step placement difference in the counter; the shell
  polls in a loop and does not require cycle-exact edges.
- **Timer1 still not matching the shell's target** -> verification must check
  the intro wordmark; if it stays gold, revisit the hblank rate or the shell's
  wait target before closing.
- **Moving the timer step changes ordering** -> rerun the timer probe and full
  suite; the existing system-clock tests must stay green.

## Migration Plan

No data migration. Timer state remains in `Machine`; roll back by restoring the
system-clock-only `timers_step` and the pre-GPU timer call.

## Open Questions

None blocking. The exact dotclock ratio and hblank phase are recorded accuracy
limitations that can be refined when a ROM needs them.
