# Design

## Context

See `proposal.md` - Why for the boot failure this change addresses.

The GPU is a plain `Gpu` struct owned directly by `Machine`. `gpu_init` and
`gpu_reset` zero the struct and call `gpu_clear_state`, which currently restores
the draw state and status but leaves the display-range registers at zero. The
GPU already parses `GP1(07)` into `display_v_start`/`display_v_end` and
`GP1(08)` into `display_mode`, but no code consumes them.

`machine_step` currently executes one CPU instruction, runs pending DMA, and
updates the interrupt line. The frontend loop in `main.cpp` runs a fixed
`MACHINE_CPU_CYCLES_PER_FRAME` instruction count per presented image. No video
clock exists, so the GPU never produces VBlank and `GPUSTAT` bit 31/13 are
static.

The shell's `vsync.c` wait polls a counter incremented by the IRQ0 callback at
`0x8005A5BC`. The kernel's VblankIrq handler is already present in the
interrupt chain; this change supplies the missing GPU VBlank source.

Once VBlank is delivered, the shell reaches `SWR` at `0x8004443C`. v2's primary
opcode table currently maps `op_swr` to opcode `0x2C` and leaves the real SWR
slot `0x2E` empty, so the CPU raises a Reserved Instruction exception. This is a
pre-existing CPU decode gap exposed by the new progress. The CPU spec already
requires SWL/SWR support, so this change includes the one-line table correction
as a prerequisite.

## Goals / Non-Goals

**Goals:**

- Generate NTSC VBlank IRQ0 at the configured `Y2`, using a real scanline and
  field clock.
- Make `GPUSTAT` bit 31 and bit 13 track the documented 240p/480i field state
  closely enough for BIOS and library code that polls them.
- Restore the documented display defaults on reset.
- Present the frontend at the emulated VBlank boundary.
- Keep the GPU state plain, fixed-size, and machine-owned.

**Non-Goals:**

- PAL console or PAL display-mode timing.
- Timer 0/1/2, hblank, and dotclock outputs.
- Exact historical behavior for `GP1(07)`/`GP1(08)` writes in the middle of a
  field, and the full 480i `bit13` transition-line table.
- Display-area scanout, 24bpp output, and frontend letterboxing.
- GP0 VRAM-to-CPU readback (`0xC0`), GPUREAD data, and the GPUSTAT RFFL bit.
- GPU FIFO/busy timing or DMA-request changes.

## Decisions

### The GPU owns the scanline clock

Add the timing state directly to `Gpu`:

```text
u32 scanline;            // 0 .. field_lines-1
u32 field_lines;         // 263, or 263/262 when interlaced
bool long_field;         // current 480i field parity
u64 line_accumulator;    // half-cycles within the current scanline
bool vblank;             // current VBlank state
bool field_ready;        // set when VBlank starts, cleared by the frontend
```

`Gpu` already owns `display_v_start`, `display_v_end`, and `display_mode`, so
keeping the clock there avoids duplicating display state in `Machine` or
introducing a separate timing object. There is no allocation; the fields live
in the existing machine-owned struct.

`machine_step` calls `gpu_step(&machine->gpu, MACHINE_CPU_CYCLES_PER_STEP)`
after the CPU and DMA work. `gpu_step` returns whether VBlank started, and
`machine_step` raises interrupt source 0 when it did. The GPU remains
independent of the interrupt controller.

Alternative considered: a machine-level frame counter using
`MACHINE_CPU_CYCLES_PER_FRAME`. It is simpler, but it ignores `Y1`/`Y2`, field
length, interlace, and `GPUSTAT`, and would need to be replaced by this model
later. The user chose the scanline model, so the frame counter is not retained.

### Half-cycle fixed-point accumulator

NTSC mode on an NTSC console takes 2152.5 CPU cycles per scanline. Store the
line period as 4305 half-cycles and add two units per CPU tick:

```text
line_accumulator += 2
while (line_accumulator >= 4305):
    line_accumulator -= 4305
    advance scanline
```

This represents the half-cycle exactly without floating point and keeps the
per-step work to one add and a compare. `u64` leaves room for future multi-cycle
instruction costs. A rounded integer period was rejected because the extra
0.5 cycle per line would accumulate across a field; the fixed-point form is
hardly more work.

The machine estimates **3 CPU cycles per retired instruction** through
`MACHINE_CPU_CYCLES_PER_STEP` rather than treating an instruction as one cycle.
The shell's VSync timeout loop is short: 0x8000 iterations of a roughly
six-instruction loop is about 196k instructions, while a one-cycle-per-
instruction field is about 566k instructions, so the wait times out before the
next VBlank. Real instructions consume multiple cycles; an estimate of three
makes the timeout span a field and lets the shell catch the VBlank. This is a
timing approximation, not a claim of cycle accuracy, and will be replaced by
per-instruction costs when cycle accounting lands.

### Field lengths and VBlank range

For NTSC:

- 240p: every field is 263 lines.
- 480i: fields alternate 263 and 262 lines.

The field length is selected from `display_mode` bit 5 (interlace) at the start
of each field. `Y1` and `Y2` are read from `GP1(07)` each scanline. For the
normal display range `Y1 < Y2`, VBlank is:

```text
scanline >= Y2 || scanline < Y1
```

The transition from non-VBlank to VBlank raises the IRQ0 request exactly once.
The `vblank` flag is initialized from the reset state so line 0 does not create
a spurious request at power-on. If `Y2` is at or beyond the field length, no
VBlank request is generated, matching the documented "Y2 past the last
scanline gives no vblank IRQ."

`GP1(07)` writes are used immediately on the next scanline. `GP1(08)` changes
the interlace mode at the next field boundary. Exact mid-field transition tables
are intentionally not modeled.

### GPUSTAT field bits

Update only bits 31 and 13 through a mask that preserves draw state, DMA,
display enable, and GPU IRQ bits.

- 240p: bit 31 is zero in VBlank and follows scanline parity during displayed
  lines. Bit 13 reads one after reset.
- 480i: bit 31 is one only during the long field's displayed lines and zero in
  the short field and VBlank. Bit 13 uses the simplified field value: one for
  the long field, zero for the short field.

The exact 480i `bit13` transition line depends on `Y1`/`Y2` and is deferred. The
simplified field value still distinguishes the two fields and satisfies the
BIOS/library uses we can observe now.

### Reset restores the documented display defaults

`gpu_clear_state` will set:

```text
display_start_x = 0
display_start_y = 0
display_h_start = 0x200
display_h_end   = 0xC00
display_v_start = 0x10
display_v_end   = 0x100
display_mode    = 0        // 256x240 NTSC
display_enabled = false
status          = 0x14802000
scanline        = 0
field_lines     = 263
long_field      = true
line_accumulator = 0
vblank          = true      // line 0 is inside the default VBlank
```

`GP1(00)` calls `gpu_soft_reset`, which calls `gpu_clear_state`, so it restarts
the field clock. The documented "IRQ0 at once if written during active display"
and the exact `Y2+1` reset timing are not modeled; the restarted field starts at
line 0 and raises the next IRQ0 when it reaches `Y2`. This is recorded in the
design risks.

### Frontend presents at VBlank

`gpu_step` sets `field_ready` when VBlank starts. The SDL loop in `main.cpp`
steps until `field_ready`, clears it, flushes TTY output, and calls
`frontend_present`. The headless loop keeps stepping without a frame boundary.
`MACHINE_CPU_CYCLES_PER_FRAME` is removed; `machine_run_frame` runs until the GPU
reports the next field boundary and clears the frame scratch at the start.

This aligns presentation with the emulated VBlank and removes the old fixed
instruction count from `main.cpp`. The frontend still presents the whole VRAM;
display-area cropping is out of scope.

### Prerequisite CPU decode fix

MIPS `SWR` is primary opcode `0x2E`. The v2 table currently installs `op_swr`
at `0x2C` (a MIPS III `SDL`/reserved slot) and leaves `0x2E` null. Move
`op_swr` to index `0x2E` and leave `0x2C` null. No other opcode moves.

This is required for the BIOS checkpoint: the shell executes
`swr $at, 0($t9)` at `0x8004443C` immediately after the first VBlank-driven
progress. It is a decode correction, not new CPU behavior.

### Interrupt source constant

Add `INTERRUPTS_IRQ_VBLANK = 0` to `interrupts.h`. `machine_step` raises that
source when `gpu_step` reports a VBlank start. The interrupt controller already
implements edge latching, masking, acknowledgement, and `CAUSE.bit10`, so no
interrupt-controller behavior changes.

## Risks / Trade-offs

- **Three CPU cycles per instruction is an estimate** -> The scanline clock is
  instruction-count based, not cycle-accurate. DMA, drawing, and memory
  waitstates do not advance it. The estimate lets the BIOS VSync wait span a
  field; games that depend on exact scanline timing will need a later timing
  refinement.
- **Simplified 480i bit13** -> The exact transition-line table is deferred, so
  software that depends on the precise bit13 edge inside VBlank may misbehave.
  The field value still distinguishes long and short fields.
- **Simplified mid-frame GP1 writes** -> `GP1(07)`/`GP1(08)` changes apply at
  the next scanline/field instead of reproducing the documented transition
  table. This is acceptable for the boot path but not for all games.
- **IRQ0 acknowledgement** -> If the kernel's VblankIrq handler does not
  acknowledge `I_STAT` bit 0, the line stays asserted and the CPU can re-enter
  the exception. Verify with the BIOS run and inspect `I_STAT`/PC if it storms.
- **VBlank during existing tests** -> CPU tests boot the BIOS and will now see
  VBlank interrupts. The kernel should handle them, but the CPU and GPU suites
  must be rerun. Bare-metal GPU/PeterLemon tests leave `I_MASK` clear and should
  remain unaffected.
- **GPUSTAT bit 31 parity** -> The exact 240p start parity is not documented in
  the fetched pages; the model uses scanline parity and zero during VBlank. This
  is a deferrable accuracy question.
- **Removing the frame constant** -> `MACHINE_CPU_CYCLES_PER_FRAME` is used by
  the frontend and `machine_run_frame`; both must move to the GPU field boundary
  in the same change.

## Migration Plan

No external data or saved state changes. The change is internal to the v2 core
and ships with the normal `psx2` build. Rollback is a revert of the GPU timing
fields, the machine/frontend wiring, and the GPU spec delta.

## Open Questions

- The exact `GP1(00)` reset timing and the full 480i `bit13` transition table
  can be refined later without changing this change's approach or task
  breakdown.
- Timer 1 may be needed for `VSync` modes beyond the counter wait; that belongs
  to the future timer change.
- The exact 240p `bit31` start parity can be checked against hardware traces or
  a dedicated test ROM later.
- The first post-VBlank wait observed on the retail BIOS is the GPUSTAT RFFL
  loop at `0x800509AC`, waiting for GP0 VRAM readback (`0xC0`). That is the
  next GPU dependency and is intentionally outside this change.
