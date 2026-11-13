# Tasks

## 1. Timer module and registers

- [x] 1.1 Create `src/v2/timers.h`/`timers.cpp` with three timer channels, reset, and 16-bit `COUNT`/`MODE`/`COMP` reads and writes; add the files to `src/v2/CMakeLists.txt`. Verify a temporary probe writes and reads back all three registers.
- [x] 1.2 Route `0x1F801100..0x1F80112F` through the machine I/O callbacks and reset the timer block in `machine_create`/`machine_reset`. Verify a probe through the bus sees the timer registers instead of the raw byte array.

## 2. Counting and flags

- [x] 2.1 Advance the timers from `machine_step` using the system clock, with Timer2's `/8` prescaler. Verify a probe shows Timer1 counting up and Timer2 advancing once per eight cycles.
- [x] 2.2 Implement target compare, overflow, `ZRET`, `EQUF`/`OVFF`, and the mode-write reset with flag clears on mode read. Verify a probe reaches the target, resets when `ZRET` is set, wraps at `0xFFFF` when clear, and clears the flags after reading the mode.

## 3. Interrupts and integration

- [x] 3.1 Add timer interrupt sources 4-6, pulse/toggle and one-shot/repeat behavior, and the rising-edge integration in `machine_step`. Verify a target interrupt sets the timer's `I_STAT` bit, an acknowledge clears it, and one-shot mode suppresses a second request until a mode write.
- [x] 3.2 Run `ctest --test-dir out/build/x64-windows -R psx2` and both ROM manifests. Verify 4/4, 18/18, and 29/29.

### Task 3.2 note

The intro color check moved to the follow-up below. With timers running the blue
ramp is current from about 4.5 s to 7.4 s, the gold ramp starts at about 7.4 s,
and the first wordmark draw is about 9.3 s; the shell then holds the gold phase
for more than 17 s. Timer1 works, but the shell's phase trigger is outside this
change.

### Task 3.2 result

The regression checks pass (`ctest` 4/4, GPU 18/18, PeterLemon 29/29), but the
intro check does not: with timers running, the blue ramp is current from about
4.5 s to 7.4 s, the gold ramp starts about 7.4 s, and the first wordmark draw is
about 9.3 s; the shell then holds that phase for more than 17 s. Timer1 is
working but the wordmark still samples the gold ramp, so the design's stop rule
applies: the remaining ordering is in the shell's phase trigger, not the timer
counter.

## Workflow follow-up

- Investigate the SCE intro phase trigger in a separate change (suggested name
  `investigate-sce-logo-phase-trigger`); Timer1 is no longer the blocker.
- Sync the `emulator/timers` delta and archive this change.
