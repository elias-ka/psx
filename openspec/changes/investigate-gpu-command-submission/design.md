# Design

## Context

See `proposal.md` - Why for the deadlock and the affected subsystem.

The v2 GPU is a plain `Gpu` struct with synchronous command execution. GP0
words are decoded and finalized in `gp0_write`, and the rasterizer writes VRAM
immediately. GPUSTAT is initialized to `0x14802000`; GP1(02) clears bit 24,
GP1(04) updates the direction bits 29-30, and the draw-state commands update
the low bits. There is no command FIFO or pending-word state, so bits 26
(IDLE), 28 (WFEP), and 25 (DREQ) never reflect submitted work. GP1(04) also
never updates DREQ.

DMA2 runs synchronously from `dma_run_pending`: linked-list and block
transfers forward every payload word to GP0, then `dma_finish_channel` clears
the start/force bits and raises IRQ3 when the channel and master enables are
set. GPUSTAT's DMA-request bit is not modeled.

The shell's flusher at `0x80050DAC` owns a ring at `0x800DDE98`, guarded by a
busy flag at `0x800792C4`. It sets a wait mask `s0 = 0x10000000` (WFEP), tests
GPUSTAT, calls `func_80051300` when the queue has an entry, submits the queued
callback through `jalr`, and jumps back to `0x80050DFC` to repeat. The
observed live state after the SONY phase is:

- flips drop to about one per second, and VRAM stays on the same SONY frame;
- wait loop `0x80050E68`..`0x80050E90` dominates the PC samples;
- `s0 = 0`, `s1 = 0`, `s2 = 0`, `s3 = 0` while the wait mask should be
  `0x10000000` and the ring base should be `0x800DDE98`;
- ring indices 42/43, busy flag 0;
- `func_80051300` sees `563 >= 323` and reports no queued work.

Two facts point in different directions: the GPU status bits are already
asserted for the shell's first status test, but the flusher's saved locals are
zero after the submit callback. The trace in this change has to separate those
causes before changing behavior.

Hardware references: `ps1_docs/gpu/status-register.md`,
`ps1_docs/gpu/i-o-ports-dma-channels-commands-vram.md`,
`ps1_docs/gpu/drawing-timings.md`, `ps1_docs/gpu/rendering-attributes.md`,
and `ps1_docs/system/dmachannels.md`.

## Trace Results

The temporary trace (`PSX2_TRACE_FLUSHER`) captured 1065 flusher entries, 562
submit calls, and 1061 callback returns over the SONY phase. The evidence:

- The flusher's entry arguments are stable; the ring is at `0x800DDE98` and the
  submit callback is `0x80050B28`.
- The submit callback preserves `s0..s3`; every normal return shows
  `s0=0x10000000`, `s1=0x800DDE98`, `s2=0x01000000`, `s3=0x04000000`.
- GPUSTAT bit 28 (WFEP) is asserted throughout, so the flusher's first status
  test passes. The GPU status is not the blocker.
- The queue indices advance normally (0/1, 1/2, ... 42/41) and the busy flag is
  set during submission.
- The ring at `0x800DDE98` holds three-word entries (function, argument 0,
  argument 1); the last submit calls `0x80050B28` with `a0=0x800EB8D4` and
  `a1=0`. `0x80079D9C` and `0x800DEA5C` advance by one per frame and stay 240
  apart; they are not the ring indices. `func_80051300` compares them and
  reports no work while the second is not below the first. Their exact role is
  unresolved and is not needed for the deadlock.
- The deadlock begins at an interrupt taken at `EPC=0x80050F20` (the
  instruction after the flusher's `jalr`). The kernel saves the correct
  interrupted context to the TCB at `0x8000E1F4`. The VBlank callback then
  re-enters the flusher, and after the callback a second exception saves
  **zero** `s0..s3` to the same TCB through the kernel save instructions at
  `0x00000D5C`..`0x00000D68`. The exception return resumes the flusher with
  `s0..s3 = 0`, so its wait mask becomes zero and `0x80050E68` spins forever.
- The zero values match the kernel's `EntryInt` jump buffer, whose `r16..r23`
  are zeroed by `ResetEntryInt`, not the interrupted flusher context.

Refined classification: the CPU's interrupt acceptance and the kernel's TCB
save are correct. The loss is caused by the synchronous DMA completion
interrupt. The callback's `CHCR` write at `0x80050B7C` raises IRQ3 immediately
(`ISTAT dma 000->008`), the VBlank handler acknowledges it at `0x8005A298`,
and the callback starts another transfer. The new IRQ3 is pending when the
kernel restores SR in `ReturnFromException` (`0x80000F80`), so a second
exception is taken before the GPR reload and saves the zeroed `EntryInt`
registers over the interrupted flusher context. A 1024-word GPU DMA takes about
1100 cycles as a plain burst (`ps1_docs/system/dmachannels.md`), so the
transfer is not instant on hardware.

The GPU command-submission status work remains a real missing behavior, but it
does not unblock the boot logo. The boot unblock is DMA completion timing.

### Phase wait after the DMA fix

With deferred DMA completion the original flusher deadlock is gone: the trace
shows no zeroed return and the ring wraps at index 63. The visible boot still
freezes on the last SONY frame. In a no-trace run the display start is pinned
at `241`; the VBlank counter at `0x80079D9C` advances at about 50 Hz (it is
incremented by `0x8005A5E0` in the VBlank handler), and the shell spins in its
VSync wait at `0x80059DA4`..`0x80059E10`. `0x800DEA5C` is not a frame counter:
`0x800512E8` sets it to its argument plus 240.

The remaining wait is outside the GPU/DMA path. The low-address kernel code at
`0x1B80` is the event/thread scheduler, and shell `0x80058628` reads a device
status bit, so the next suspects are kernel event delivery, timers, or the
CD-ROM shell path before the SCE draw.

## Goals / Non-Goals

**Goals:**

- Explain the flusher's deadlock with a recorded trace: queue indices, callback
  target, entry/exit registers, GPUSTAT reads, and whether a syscall or thread
  switch occurs inside the callback.
- Implement the confirmed missing behavior so the shell consumes its pending
  queue entry and reaches the SCE/PlayStation logo phases.
- Make GPUSTAT command-submission bits observable and consistent with queued
  command work and the configured DMA direction.
- Make DMA completion and its interrupt request follow the transfer's emulated
  duration so a transfer started inside an exception handler cannot preempt the
  kernel's context restore.
- Validate the SCE diamond with a VRAM capture before deciding whether the
  rasterizer needs changes.

**Non-Goals:**

- Modeling the full 16-word GP0 FIFO or cycle-accurate command timings; only
  the DMA completion delay is modeled.
- Rewriting the rasterizer, display scanout, or the frontend.
- Fixing unrelated BIOS or disk paths; the change stops at the boot logo
  transition.
- Changing the frozen v1 emulator.

## Decisions

### Trace the flusher before changing hardware behavior

Add temporary, local diagnostics rather than guessing: log the flusher entry
(`ra`, `sp`, `a0`..`a3`), the ring indices and busy flag, the callback pointer
loaded at `0x8007925C`, and `s0`..`s3` before and after the `jalr`. Also record
whether the callback executes a `syscall`, enters the exception vector
`0x80000080`, or changes the active thread. The trace is removed once the
decision is recorded in this design.

Alternative rejected: implement FIFO timing first. The observed status bits
already satisfy the shell's first test, so timing alone does not explain the
zeroed wait mask.

### Decision gate: GPU status vs register preservation

- If the callback returns normally but `s0`..`s3` change, treat it as a CPU or
  kernel-context defect. Add an `emulator/cpu` spec delta for the preservation
  behavior, then fix the save/restore path (exception entry/return, syscall
  stub, or thread context) instead of patching the shell.
- If the registers are preserved and the queue index still does not advance,
  treat it as a GPU/DMA submission problem: model the status transitions and
  the DMA request/completion the flusher waits for.
- If both are needed, do the CPU fix first and re-run the trace; the GPU change
  stays the second step.

### Keep the GPU's command-submission state in the existing struct

Add small fields to `Gpu`: a pending-word count or a command-active flag, plus
the current DMA direction already stored. No allocation, no queue container:
the struct stays arena-free and the state is plain data. Update bits 26/28 on
`gp0_write` and `gp0_finalize`, and bit 25 when GP1(04) changes or the FIFO
empties. When a command's final word is consumed, both ready bits return to
asserted. This is enough for the shell's polling pattern without inventing
cycle-accurate FIFO timing.

Alternative considered: a fixed 16-word FIFO with deferred execution. It
would better match hardware, but it expands the change into command timing and
risks breaking existing golden tests for no proven benefit. If the trace shows
the shell needs a genuinely non-empty backlog, extend the design before
implementation.

### DREQ follows the GP1(04) direction

GPUSTAT bit 25 is derived from the stored direction: off reads 0; WFNF/WFEP
read the FIFO-not-full/empty state; RFFL reads the RFFL bit. Compute it when
status is updated or read so the three modes cannot drift from the direction
bits.

### DMA completion uses the transfer duration

Keep the DICR flag update immediate at the end of the transfer's emulated
duration, but remember the transfer word count and defer the IRQ3 request until
that duration has elapsed. Add two plain fields to `Dma` (`irq_pending` and
`irq_delay`), compute the delay from the transfer size (`words + fixed
overhead`), and drain it from `machine_step` in CPU-cycle units. The transfer
itself can still update RAM/VRAM synchronously; only the completion interrupt
is time-based. This keeps the change small and avoids a full GPU FIFO model.

Alternative considered: implement the 16-word GP0 FIFO and let the DMA stall
on the GPU request. That is the more accurate long-term model, but it expands
the change into command timing and is not needed to move the interrupt past the
kernel's restore window. Revisit if a later consumer needs FIFO-visible
behavior.

### Verify the diamond; do not assume a rasterizer defect

Once the shell reaches the SCE phase, dump the visible VRAM rectangle and
compare the shape with a reference frame. Check the `0x38` Gouraud quad path
first: the two-triangle split, vertex winding, drawing offset, draw-area
clipping at the 241-row buffer origin, and Gouraud interpolation. Change the
rasterizer only if the capture shows a shape difference that the geometry
explains. The earlier triangle was the SONY phase, not the SCE diamond, so it
is not evidence of a rasterizer bug.

## Risks / Trade-offs

- **Temporary diagnostics in the core** -> Keep them behind a local build-time
  or environment gate, remove them after the trace, and never ship them in the
  final change.
- **Over-modeling command timing** -> Limit the first implementation to the
  ready-bit transitions the shell observes; defer FIFO timing until a second
  consumer needs it.
- **The trace changes behavior** -> Logging must not alter register values or
  timing-sensitive paths; sample from the machine context instead of adding
  writes to the GPU or DMA state.
- **DMA timing changes visible ordering** -> If software polls `DICR` instead
  of waiting for IRQ3, keep the `DICR` flag update at the completion point and
  defer only the interrupt request. Validate with the shell's flusher trace.
- **Synchronous DMA hides completion timing** -> The delay is derived from the
  transfer word count; if the shell needs a longer window, increase the fixed
  overhead rather than adding arbitrary sleeps.
- **One BIOS revision** -> Validate with SCPH-1001 first; note other revisions
  as later verification rather than tuning constants to one image.
- **Synchronous DMA hides completion timing** -> If the shell needs an IRQ3 or
  a DMA-request edge, model the request state rather than adding arbitrary
  delays.

## Migration Plan

No external data or saved state changes. The work is internal to `src/v2` and
the GPU spec. Rollback is a revert of the GPU status fields and the confirmed
fix; the archived display-output behavior is unaffected.
