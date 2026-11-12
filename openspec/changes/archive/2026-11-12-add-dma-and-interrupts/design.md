# Design

## Context

See `proposal.md` - Why for the boot failure this change addresses.

The v2 core is a data-oriented collection of plain structs owned by `Machine`:
`Bus`, `Cpu`, and `Gpu` currently live directly in `Machine`, and device MMIO is
dispatched through a linear region table in `bus.cpp`. `Machine` owns all
long-lived storage from a persistent arena, has no heap allocation in the hot
path, and already has a single-step entry point (`machine_step`) that the BIOS
headless mode and both frontends call.

Today `machine_io_read`/`machine_io_write` service every address in
`0x1F801000..0x1F801FFF` by copying bytes to and from `Machine::io_regs`. The GPU
is registered before that fallback, so its region wins. New device regions must
be registered the same way: before the fallback.

The CPU already implements the architectural interrupt entry: `check_interrupt`
takes `EXC_INT` when `SR.IE`, `SR.IM`, and `CAUSE.bit10` are set. Nothing in the
machine sets `CAUSE.bit10` today.

## Goals / Non-Goals

**Goals:**

- Provide enough DMA and interrupt behavior for the retail BIOS shell to finish
  its OTC transfer, submit its GPU ordering table, and progress to the next
  hardware dependency.
- Keep device state as plain structs owned by `Machine`, with no heap
  allocation and no virtual dispatch.
- Model the documented register semantics that software polls or acknowledges:
  `CHCR` completion, `DPCR` enables, `DICR` flags, `I_STAT` acknowledge, and
  `I_MASK` gating.

**Non-Goals:**

- Cycle-accurate DMA timing, chopping, CPU stalls, and the deferred CPU write
  queue.
- DMA channels 0, 1, 3, 4, and 5, and any MDEC, CD-ROM, SPU, or PIO device.
- GPU command FIFO timing and GPUSTAT scanout/field bits.
- GPU VRAM readback (GP0 `0xC0`); the DMA2 device-to-RAM path reads GPUREAD
  and currently receives zeros.
- VBlank and timer interrupt sources; this change only provides the controller
  that such sources will drive.

## Decisions

### DMA state layout and lifetime

Add a `Dma` struct in `src/v2/dma.h`:

```text
struct DmaChannel { u32 madr; u32 bcr; u32 chcr; };
struct Dma {
    DmaChannel channel[7];
    u32 control;      // DPCR
    u32 interrupt;    // DICR
    u32 pending_mask; // channels waiting to run
};
```

`Dma` lives directly inside `Machine` and is zero-initialized there. There is no
per-device allocation. `dma_reset` restores the documented power-on values:
`DPCR = 0x07654321`, `DICR = 0`, all `MADR`/`BCR` zero, and `D6_CHCR = 0x2`.

Alternative considered: allocate DMA state from the persistent arena on
creation. Rejected because the state is fixed-size and already owned by the
machine, and the machine spec requires device state to be machine-owned rather
than independently allocated.

### DMA requests are queued and run at the end of the machine step

A register write that requests a transfer sets the channel's bit in
`pending_mask`. `machine_step` runs pending channels immediately after
`cpu_step` returns and before the interrupt line is updated.

This means the instruction after a `CHCR` write observes a completed transfer,
which is what the BIOS poll loop and the JaCzekanski OTC test expect, while
avoiding re-entrancy inside `bus_write32` and `machine_io_write`. A channel that
is requested while disabled in `DPCR` stays pending; the next step re-checks
`DPCR`, so enabling the channel starts it without a separate callback.

Alternative considered: run the whole transfer synchronously inside the `CHCR`
write handler. It has the same observable completion point for polling software
but nests a 64 KiB OTC walk and GPU traffic inside an MMIO store. The queued form
keeps the bus handler small and is the natural place to add per-step budgets
later.

Known deviation: the real CPU can continue during DMA and stalls only on
arbitration, and a DMA6 transfer starts a few cycles after the `CHCR` write. v2
runs the transfer to completion between instructions. This is recorded as a
timing deviation for the BIOS bring-up phase.

### OTC is a downward word walk with a 24-bit address counter

For channel 6, `MADR` and the word address are masked to 24 bits. The transfer
writes `BCR` words starting at `MADR`, decrementing by four. Each word contains
the next lower address; the final word at the lowest address contains
`0xFFFFFF`. `BCR = 0` is treated as `0x10000` words.

`D6_CHCR` accepts only the documented OTC-visible fields: bit 1 always reads
one, bits 24 (start), 28 (force), and 30 are writable, and bits 29 and unused
fields read zero. Completion clears the start and force bits and leaves the
pause bit's documented value untouched. Direction, step, and sync-mode fields
are ignored, matching the hardware tests in
`roms/tests/JaCzekanski-ps1-tests/dma/otc-test`.

References: `ps1_docs/system/dmachannels.md` (channel summary, OTC restrictions,
`BCR` zero maximum) and the OTC test source for readback masks.

### GPU linked-list DMA consumes headers and forwards only payloads

For channel 2 in sync mode 2, each node begins with a header at `MADR`:
bits 0-23 are the next node address and bits 24-31 are a payload word count.
Payload words are read from consecutive words and written to GP0 at
`0x1F801810`. Header words are not written to GP0 for the common case
(`CHCR` bit 8 clear). The transfer ends when the next address is `0xFFFFFF`;
`MADR` then reads `0x00FFFFFF` and `CHCR` bit 24 clears.

Node and payload-word budgets are enforced to keep a malformed or
self-referential list from hanging the emulator. Exceeding either budget stops
the transfer and reports a DMA bus error. The budgets are implementation guards,
not documented hardware limits; they are set high enough not to affect valid BIOS
and game lists.

References: `ps1_docs/system/dmachannels.md` (linked-list header format, end
marker, `CHCR` bit 24 behavior) and `ps1_docs/gpu/status-register.md` (GP0
write/DMA request state).

### GPU block DMA is implemented for the RAM-to-device direction

For channel 2 in sync mode 1, `BCR` low 16 bits are the block size and high 16
bits are the block count; zero in either field means `0x10000`. In the
RAM-to-device direction the controller reads a word from RAM and writes it to
GP0, stepping `MADR` by plus or minus four according to `CHCR` bit 1.

Device-to-RAM block transfers follow the same DMA path but read GPUREAD and
write RAM. GP0 VRAM readback (`0xC0`) is not implemented, so this direction
currently transfers zeros; it is outside the BIOS upload path and is not
validated by this change.

### DICR and DPCR follow documented flag semantics

`DICR` stores bits 0-6 (per-channel interrupt enables), bit 15 (bus error),
bits 16-22 (channel masks), and bit 23 (master enable). Bits 24-30 are channel
flags; writing one to a flag clears it. Bit 31 is read-only and is recomputed
after every write and after every completion as:

```text
bit31 = bit15 OR (bit23 AND any channel flag)
```

A channel completion sets its flag only when both its mask bit and the master
enable are set. A zero-to-one transition of bit31 requests interrupt source 3.
`DPCR` stores bits 0-30 (reset `0x07654321`); a channel's master-enable bit is
bit `3 + 4*N`.

Assumption: `DICR` bit 15 is treated as a normal read/write status bit. A DMA
bus error sets it; software may clear it by writing zero. The documentation
describes it as R/W and does not specify write-one-to-clear semantics.

References: `ps1_docs/system/dmachannels.md` (DPCR and DICR layouts,
bit31 recomputation, IRQ3 edge).

### Interrupt controller is a thin aggregator

Add an `Interrupts` struct with `status` and `mask` fields in
`src/v2/interrupts.h`. `I_STAT` occupies `0x1F801070` and `I_MASK`
`0x1F801074`. Raising a source ORs its bit into `status`; the bit stays set
until software writes a zero to it. Writes to `I_STAT` clear bits whose written
value is zero, matching "0=Clear, 1=No change". Bits 11-15 read zero.

After every device update, `machine_step` calls
`interrupts_update_cpu(&machine->interrupts, &machine->cpu)`, which sets or
clears only `CAUSE.bit10` from `(status & mask) != 0`. Bits 8 and 9 are
preserved. This keeps the CPU core unchanged and avoids giving devices direct
pointers to the CPU.

Alternative considered: let each device call an interrupt callback with a
machine context. Rejected for this change because a single aggregation point is
simpler, matches the hardware's single IRQ line, and keeps the DMA unit free to
only report source 3.

References: `ps1_docs/system/interrupts.md` (I_STAT/I_MASK, edge behavior,
acknowledge order, CAUSE bit 10).

### MMIO registration order and reset

New regions are registered in `machine_create` before the existing
`0x1F801000` fallback:

```text
0x1F801070  8   interrupts_read / interrupts_write
0x1F801080  0x80 dma_read / dma_write
0x1F801810  8   gpu_read / gpu_write          (existing)
0x1F801000  0x1000 machine_io_read / machine_io_write (fallback, registered last)
```

The fallback continues to serve memory control, SIO, CD-ROM, SPU, and any other
unimplemented ports. `machine_reset` resets DMA and interrupt state after
`bus_reset` and before `cpu_reset`, then calls `interrupts_update_cpu` so the
reset CPU state has a clear `CAUSE.bit10`. A `DCHECK` after registration can
assert that reads of `0x1F801070` and `0x1F801080` no longer land in `io_regs`.

The dead GPUSTAT bytes in `machine_io_defaults` are removed because the GPU
region owns that status register.

## Risks / Trade-offs

- **Synchronous DMA completion timing** -> The BIOS poll loop and the current
  test ROMs see completion between instructions. Games that rely on cycle-level
  interleaving or CPU stalls will not be accurate until a later timing change.
- **Malformed linked lists can hang** -> Enforce a node/word budget and report a
  DMA bus error when it is exceeded.
- **GPU device-to-RAM transfers are absent** -> The BIOS upload path does not
  need them. VRAM readback is a separate GPU capability; until it exists, those
  transfers can read zeros or be treated as unsupported.
- **DICR bit 15 semantics are under-documented** -> Treat it as a normal R/W
  status bit and document the assumption; revisit if the BIOS or a test ROM
  depends on different behavior.
- **Register-order regressions** -> If a new region is registered after the
  fallback, its writes silently land in `io_regs`. Keep registration before the
  fallback and add a debug assertion.
- **Bus fault handling** -> Every DMA read/write checks the configured RAM window
  (the bus mirror size) and `bus->fault`, then stops the transfer with a DICR
  error instead of continuing with invalid data. The RAM-window check is needed
  because the bus maps BIOS and scratchpad without a fault.
- **No write queue** -> DMA sees every store immediately because the bus commits
  stores eagerly. That is more permissive than the documented 4-entry queue and
  is a known deviation from `openspec/changes/archive/2026-11-11-bus-fastmem`.

## Migration Plan

No external data or saved state changes. The change is internal to the v2 core
and is deployed with the normal `psx2` build. Rollback is a revert of the new
device files and the machine wiring.

## Open Questions

- Whether the shell expects the GPU DMA completion through `CHCR` polling,
  `DICR`/IRQ3, or both. The change implements both, so this does not affect the
  design.
- The first post-DMA wait observed on the retail BIOS is the shell's
  `VSync: timeout (1:0)` loop, not the CD-ROM command path. VBlank/IRQ0 is the
  next hardware dependency; the CD command details remain a later question.
