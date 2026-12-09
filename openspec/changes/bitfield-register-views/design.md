# Design

## Context

The `introduce-bitfield` change added `src/core/bit_field.h` and proved the pattern on `CachedOp` and the JIT registry (see the archived change). Device registers still expose their layouts as scattered `1u << n` masks and open-coded shifts: GPUSTAT bits are set at four sites in gpu.cpp, TPAGE/TEXWINDOW are decoded by hand per primitive in raster.cpp (`make_texture`), DMA CHCR and SPUCNT use named masks from headers, ADSR1/ADSR2 are unpacked by shift arithmetic in spu.cpp, and GTE/MDEC/CD-ROM decode command and status bytes inline. All such structs are single-instance or small fixed arrays inside `Machine`, are initialized by `mem_zero`-style resets, and (per audit) are not copy-assigned — compatible with the deleted copy-assignment rule. See proposal.md for scope and exclusions.

## Goals / Non-Goals

**Goals:**

- Named `BitField` views for every in-scope register layout listed in the proposal, transcribed from the existing decode sites and cross-checked against ps1_docs.
- Identical behavior and timing: same masks, same values, same cycle counts. Field extraction compiles to the same shifts as today.
- One commit per subsystem, each building and passing its ROM suite, so any regression bisects to one register family.

**Non-Goals:**

- The excluded areas listed in proposal.md (instruction word, COP0, raster inner loops, whole-mask registers, sequential bitstreams, byte protocols).
- Consolidating state booleans that mirror status bits (e.g. CD-ROM `reading`/`seeking`/`playing`, GPU `display_enabled`): views are added over the stored register words only; existing state fields stay authoritative.
- Any `BitField` API change. The class from `introduce-bitfield` is used as-is.

## Decisions

### Two application patterns

1. **Member overlay unions for stored registers.** The raw `u32`/`u16`/`u8` field is replaced by an anonymous union keeping the same raw member name, plus `BitField` members for the named subfields. Existing whole-word accesses (`gpu->status`, `ch->chcr`) keep compiling and meaning the raw word; new field accesses use the view names. Anonymous unions are used where the register is used in exactly one struct (GPUSTAT `status`, display mode, DMA CHCR, SPUCNT `control`, timer `mode`, SIO control words, CD-ROM `mode`/`stat`, MDEC `control`, voice ADSR registers, GTE `flag`).
2. **Named shared union types where a layout is reused.** TPAGE and TEXWINDOW words live in both `Gpu` and `RasterState`. Define `union TpageBits { u32 value; BitField<...> page_x; ... }` and `union TexWindowBits {...}` in gpu.h/raster.h and use them as the member types in both structs. Raster helpers that take a raw `u32` keep their signatures and receive `.value`; `effective_tpage`'s bit-merge stays raw-word arithmetic. The one whole-field assignment between the structs (`state->tpage = gpu->tpage` in `gpu_current_raster_state`) becomes `.value = .value`.
3. **Temporary local views for packet/command words.** GP0 command words, GP1 parameters, GTE command words, MDEC command words, vertex parameter words, CLUT words, and XA/subheader bytes are decoded once from a local `u32`/`u16`. A small file-local union type is defined next to the decode site and initialized from the word; no stored state changes shape. Signed vertex halves use signed `BitField` fields (sign-extension already supported).

Alternatives considered: free-function accessors per register (boilerplate, churn at every access site, against the grain of the predecessor change); converting every register including whole-mask ones (interrupt/DMA-global registers are manipulated as masks, so per-bit fields would fight the arithmetic); touching raster inner-loop texel extraction (per-pixel, deferred by agreement).

### Register layouts (transcribed from decode sites, verified against ps1_docs at apply time)

- **GPUSTAT stored bits** (bits 25–28 remain derived in `gpu_status_value` and are not stored fields): DFE (10), ready bit (13), texture-page format group from display mode (16–22: 368-width flag, hres, vres, video mode, color depth, interlace), display-disable (23), IRQ request (24), field parity (31). Whole-word composition in `gpu_status_value`/`gpu_read` keeps using the raw member.
- **TPAGE**: page_x (0:4), page_y (4:1), semi-transparency mode (5:2), color depth (7:2), dither (9:1), texture-disable (11:1, confirmed against `ps1_docs/gpu/rendering-attributes.md` at apply time).
- **TEXWINDOW**: mask_x (0:5), mask_y (5:5), offset_x (10:5), offset_y (15:5).
- **Display mode (GP1(08) stored byte)**: hres (0:2), vres (2:1), video mode/PAL (3:1), color depth (4:1), interlace (5:1), 368-width flag (6:1).
- **DMA CHCR**: direction (0:1), step (1:1), sync mode (9:2), start (24:1), force (28:1). OTC-specific masked writes keep using the raw word.
- **SPUCNT (`Spu.control`)**: input enables (0–3), transfer mode (4:2), IRQ enable (6:1), reverb enables (7:1), noise shift (10:4), noise step (14:2).
- **ADSR1**: sustain level (0:4), release shift (4:4), decay step (8:2), attack shift (10:5), attack exponential (15:1). **ADSR2**: decay shift (0:5), decay exponential (5:1), sustain step (6:2), sustain shift (8:5), sustain decreasing (14:1), attack exponential (15:1) — positions per the existing decode in spu.cpp, cross-checked with `ps1_docs/spu/soundprocessingunitspu.md`.
- **GTE command word**: opcode (0:6), cv (13:2), v (15:2), mx (17:2), sf (19:1), lm (10:1). **GTE flag**: named fields for the individually-set fixed bits; index-parameterized saturation sets (`... >> (index - 1)`) stay raw-word arithmetic.
- **CD-ROM status byte**: error, motor-on, seek error, ID error, shell open, reading, seeking, playing (bits 0–7, per `CDROM_STAT_*` in cdrom.h). **Mode byte** fields per `ps1_docs/cdr/cdromdrive.md` (transcribe bit meanings at apply time; do not guess from usage alone). XA header bits (stereo, half-rate, 8-bit) and subheader submode flags get temporary views at their existing decode sites.
- **MDEC control**: data-out enable (29:1), IRQ enable (30:1). **MDEC command word**: command (29:3), depth (27:2), signed output (26:1), bit15 (25:1) per mdec.cpp decode, verified against the MDEC doc.
- **Timer mode**: stored bits only (sync mode, reset, IRQ enables, target-reset, clock select, gate — transcribe `TIMER_MODE_*` constants from timers.cpp and verify in `ps1_docs/system/timers.md`). The INTF bit remains composed at read time from the separate `intf` toggle, unchanged.
- **SIO0/SIO1 control**: fields per the `SIO*_CTRL/CR_*` constants in sio0.h/sio1.h. Status words stay composed from state booleans at read time, unchanged.

### GteColor

`GteColor` becomes a union of the raw `u32` word and four byte fields (r/g/b/code at 0/8/16/24), keeping `alignas(u32)` and the existing size assertion. `gte_color_word`/`gte_color_set_word` become `.value` accesses. Indexed `c[i]` sites found by audit are converted to named fields where the channel meaning is known at the site; any site that genuinely indexes by a computed channel keeps using the word helpers. If the audit shows indexed access dominates, this item is dropped from the GTE commit rather than forcing the conversion (recorded in the commit message).

### Copy-assignment audit (per subsystem commit)

Adding views deletes copy-assignment for the containing struct. Before converting each struct, grep for whole-struct assignments/copies of it (device structs, `RasterState`, `GteColor`/`Gte`, `DmaChannel`, `SpuVoice`, `TimerChannel`): known sites are handled by `.value` assignment or `mem_copy`/`mem_zero`. Resets are byte-zeroing and unaffected. `Machine` itself is arena-allocated and never assigned.

### Performance stance

Field reads compile to the same load/shift/mask as the current constants; writes become masked read-modify-write of the same word. Converted paths are per-command/per-primitive/per-transfer/per-sample-tick, not per-pixel or per-cycle. Raster texel extraction is excluded. A before/after `psx_bench --path all` (and `--path raster` if available in the build) spot-check gates the GPU and GTE commits; other commits rely on their ROM suites.

## Risks / Trade-offs

- **Wrong bit position transcribed** → Mitigation: layouts are taken from the working decode code first, then cross-checked against the cited ps1_docs page in the same commit; ROM suites per subsystem catch behavioral drift.
- **Unforeseen whole-struct assignment breaks the build** → Mitigation: deletion is a hard compile error; per-commit audit (above) plus the build is the check. Sites become `.value` copies.
- **Hot-path pessimization in GPU/GTE decode** → Mitigation: bench spot-check gate for those commits; extraction is shift/mask-identical, so regressions would indicate a missed optimization (e.g. a field read defeating dead-code elimination in `make_texture`), fixable by hoisting to a local raw word in that helper.
- **Scope creep into excluded areas** (instruction word, COP0, texels) → Mitigation: proposal lists them as out of scope; any temptation encountered during apply pauses for a separate change.

## Migration Plan

Representation-only, no persisted formats or external interfaces. Land subsystem-by-subsystem (GPU status/TPAGE/TEXWINDOW/display-mode, GPU packet decode views, DMA, SPU, GTE, CD-ROM, MDEC, timers, SIO), each commit building and passing its suite. Rollback is reverting the single subsystem commit; the `BitField` primitive itself is unaffected.
