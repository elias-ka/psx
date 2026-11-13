# Tasks

## 1. GPU hblank event

- [x] 1.1 Add `hblank_count` to `Gpu` and increment it in `gpu_advance_scanline`. Verify a temporary probe or step count shows one increment per scanline (~2152.5 CPU cycles).
- [x] 1.2 Move the `timers_step` call after `gpu_step` and pass the per-step hblank delta into the timer step. Verify Timer1 with `MODE=0x148` advances during the intro instead of staying at 0.

## 2. External clock sources

- [x] 2.1 Implement Timer1 `EXTC=1` hblank ticks and Timer0 `EXTC=1` dotclock accumulation in the timer module. Verify a probe shows Timer1 advancing one tick per hblank and Timer0 advancing at the approximate 11/7 dotclock ratio.
- [x] 2.2 Rerun the timer probe covering registers, system clock, Timer2 `/8`, compare/overflow, flags, one-shot/repeat, and IRQ modes. Verify all checks still pass.

## 3. Intro and regression

- [x] 3.1 Run the SCE intro, verify Timer1 `MODE=0x148` counts up, and record the wordmark limitation: the shell command dispatch list recolors the palette gold before drawing, so the dark-blue phase is outside this change.
- [x] 3.2 Run `ctest --test-dir out/build/x64-windows -R psx2` and both ROM manifests. Verify 4/4, 18/18, and 29/29.

## Workflow follow-up

- Sync the `emulator/timers` delta and archive the change after the intro and tests pass.

### Task 3.1 result

Timer1 now counts with `MODE=0x148` (hblank source), and the timer probe passes
all 25 checks. The intro still does not draw the wordmark blue:

```text
t=4.5s   blue ramp current, Timer1 count ~0x347E
t=6.7s   gold ramp, count ~0x825A
t=8.2s   wordmark drawn, count ~0xB6F5, red pixels only
t=8.2..35s  shell holds the gold wordmark
```

The hblank clock is necessary but not sufficient. The shell's command
dispatcher (`0x80050DFC..0x80050F38`, index at `0x8008929C`) recolors the
palette gold and then draws the wordmark as one command; the dark-blue phase
would require mapping the command list or the CD/menu phase. The stop rule
applies and the limitation is recorded in `design.md`.
