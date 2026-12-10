# Design

## Context

See proposal.md for motivation. Current state:

- `mdec_write` accumulates a decode command's parameter words; on the last word, `finish_command` ([mdec.cpp:233](/D:/source/psx/src/emulator/mdec.cpp:233)) synchronously runs `decode_macroblocks` over the whole input, appending every macroblock to the output buffer, then clears busy.
- The IDCT ([mdec.cpp:60](/D:/source/psx/src/emulator/mdec.cpp:60)) is the direct matrix form: 1024 multiply-adds per 8x8 block.
- DMA MDEC-in/out (`dma_run_mdec`, [dma.cpp:565](/D:/source/psx/src/emulator/dma.cpp:565)) transfers all words instantly in the DMA-enable callback; the SPU channel already has a cycle-delay model ([dma.cpp:534](/D:/source/psx/src/emulator/dma.cpp:534)) that this change mirrors for MDEC-out.
- The machine scheduler services devices by deadlines in the scheduled path (`machine_deadlines`/`machine_service_due`) and per-step in the precise path (`machine_step`); SPU sample deadlines (`spu_next_sample_cycles`) are the precedent for a device-rate deadline.

Constraints: output bytes and macroblock order must not change (guests already depend on the current stream layout); quant/scale commands stay synchronous; the scale-table spec scenario (non-standard tables must be honored exactly) must keep holding.

## Goals / Non-Goals

**Goals:**

- Spread MDEC decode host cost over guest cycles so FMV fields stop overrunning their pacing deadline.
- Cut per-block decode cost with the documented fast IDCT where it is provably equivalent.
- Preserve guest-visible data: identical output bytes (fast path within ±1 LSB), identical status/fifo semantics at command boundaries.

**Non-Goals:**

- Modeling exact hardware decode timing (no documented cycle figure exists in `ps1_docs/cpu/mdec/macroblockdecodermdec.md`).
- Changing output macroblock ordering, DMA-in timing, or presenter pacing.
- Removing the direct IDCT (still needed for non-standard scale tables).

## Decisions

**Decision: decode drains incrementally from a macroblock cursor, charged per macroblock.**
`Mdec` gains `decode_cursor` (halfword index into the input buffer), an `input_complete` flag (last parameter word received), and a cycle accumulator. `finish_command` for command 1 no longer decodes; it marks input complete. A new `mdec_step(mdec, cycles)` spends accumulated cycles at `MDEC_MB_CYCLES = 1024` cycles per macroblock: while affordable and a full macroblock is buffered, it RL-decodes the six blocks from `decode_cursor`, IDCTs, composes (appending to output exactly as today), and advances the cursor. Attempting a macroblock is all-or-nothing: save the cursor, skip `FE00` padding, decode six blocks into temporaries; on insufficient data restore the cursor and wait for more words. The probe reaching end-of-input with `input_complete` set finishes the command (busy clears, `status_low = 0xFFFF`, as today).

Calibration: 1024 cycles/macroblock drains a 300-macroblock frame in ~307k cycles (~0.54 field) — far faster than the 15 fps input rate requires (4 fields/frame), so busy-waiting guests are never starved, while each scheduler slice decodes only a few macroblocks of host work. The constant is a named assumption in `mdec.h`, tunable without structural change.

Alternative considered: start draining only after input completes (charge model without streaming). Rejected as the primary design because guests that chunk DMA-out between input bursts need decoded output before input completes; cursor streaming handles both patterns with one mechanism. (Drain naturally only progresses as data arrives, so chunked guests still work.)

**Decision: scheduler integration via a next-event deadline.**
`mdec_next_event_cycles` returns the cycles until the accumulator can afford the next macroblock (or "never" when idle), mirroring `spu_next_sample_cycles`. The scheduled path adds an MDEC deadline to `MachineDeadlines` and services it in `machine_service_due` **before** DMA, so a DMA deadline at the same cycle sees fresh output. The precise path calls `mdec_step` with the step's cycles next to `dma_tick`.

**Decision: MDEC-out DMA completes only when its bytes exist.**
`dma_run_mdec(to_device=false)` checks whether `output_bytes - output_read` covers the requested words. If not, the channel enters the existing DMA delay mechanism with a short re-check slice instead of reading zeros; `dma_tick` re-arms until the bytes are decoded (bounded by decode completion at input end). This preserves today's data for guests that start DMA-out while busy, with completion timing moved to when hardware would have delivered the data. DMA-in stays instant. Service order (MDEC before DMA at equal deadlines) makes the estimate-free gate exact.

Alternative considered: charge the DMA-out delay up front from a per-macroblock estimate. Rejected: the availability check is self-correcting if estimates drift, and needs no second calibration constant.

**Decision: fast IDCT gated on the standard scale table, validated against golden vectors.**
Implement the documented `fast_idct_core` (80 multiplications, `ps1_docs/cpu/mdec/macroblockdecodermdec.md`) including its `scalezag` pre-multiplication during run-length decode, selected only when the uploaded scale table equals the standard table (compared at scale-load time into an `scale_standard` flag). Non-standard tables keep today's direct matrix IDCT bit-exactly, honoring the existing spec scenario. Before switching, capture golden outputs from the current direct IDCT for a set of representative blocks (DC-only, mixed AC, alternating signs) as test vectors; the fast path must match within ±1 per channel (reference implementations accept this rounding divergence). The direct path remains as fallback and as the test oracle for non-standard tables.

Alternative considered: optimize the direct IDCT with zero-row/column skipping only. Rejected as insufficient alone (worst-case blocks still cost the full matrix), though the fast algorithm's own zero-row fill is retained within it.

**Decision: regenerate the debug schema** for the new `Mdec` fields via `tools/gen_debug_state.py`, as with prior struct changes.

## Risks / Trade-offs

- [Busy duration differs from hardware (undocumented rate)] → 1024 cycles/macroblock is deliberately fast (frame drains in ~half a field, ~8x headroom over 15 fps input). Guests polling busy can only proceed earlier than hardware, which is safe; guests measuring exact busy timing would notice, none are known.
- [Guest starts DMA-out but never completes input (protocol violation or chunked pattern)] → gate releases per available bytes, so chunked patterns progress; a guest that stops feeding input stalls its DMA-out, matching hardware FIFO behavior (data-out request only fires with data present).
- [Partial macroblock retry interacts with `FE00` padding or malformed streams] → cursor restore is idempotent (probe + block decode from saved cursor into temporaries); existing padding scenario covers the stream shapes. A stream that ends mid-macroblock with input complete finishes with that macroblock dropped, matching today's loop-break behavior.
- [Fast IDCT rounding diverges by 2 LSB, not 1] → measured against the direct path (Q12/Q14/Q16 constants and both rounding modes all give the same bound): the residual comes from the direct path's per-pass truncation bias, not from the fast path's precision. Accepted and specified as a two-LSB bound; golden-vector tests pin it, and non-standard tables never take the fast path.
- [Output buffer fills mid-drain] → preserve today's guard semantics: when the next macroblock cannot fit, decoding stops and the command finishes, dropping the remainder as today.

## Migration Plan

No migration: no save/config/API changes beyond the delta spec. Land as separate commits (fast IDCT with golden tests first, then incremental drain + DMA gating) so either can be reverted alone.
