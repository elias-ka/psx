# Design

## Context

The profile in `proposal.md` comes from a sampling profiler attached to
`psx.exe` running `SCPH1001.BIN` with Symphony of the Night mounted, sampled at
the title screen (956 samples, ~64 Hz, symbolised from a RelWithDebInfo build).
The title screen is a full `512x240` redraw every field: 122,880 texel writes
across 17 primitives, no overdraw.

Two of the three top entries are avoidable cost:

| entry | share | why it is avoidable |
| --- | --- | --- |
| `sample_texel` + `sample_texel_bilinear` | 33.4% | four taps per pixel, each with a colour-depth branch and a CLUT read |
| `timers_step` → `timer_tick` | 27.0% | `MACHINE_DEVICE_BATCH_CYCLES` is 32, and three channels walk 32 ticks each |
| `execute_cached`, block loop | ~20% | this is the emulator doing its job |

## Decision: batch the tick walk

`timer_tick` exists to turn a per-tick increment into counter, flag, and
interrupt state. Nothing outside the tick cares how many calls produced the
state, so the walk only needs to happen when an event can occur inside the
window:

```
distance_to_target = (target - counter) & 0xFFFF
compare_in_window  = distance_to_target != 0 && distance_to_target <= ticks
overflow_in_window = counter + ticks >= 0xFFFF
if (ticks < 0x10000 && !compare_in_window && !overflow_in_window)
    counter += ticks
else
    for tick in ticks: timer_tick(channel)
```

Four cases drive the shape:

- **Target equal to the counter.** The distance is zero and the walk's first
  step leaves the counter at `target + 1`, so no compare fires for a short
  window. Treating distance zero as "no event" is what the walk does; the only
  way to hit that target again is a full 65,536-tick wrap, which the
  `ticks < 0x10000` guard pushes onto the slow path.
- **Overflow.** The counter reaches `0xFFFF` and resets, so an interval that can
  reach `0xFFFF` must walk.
- **Multiple wraps.** An interval of `0x10000` ticks or more can wrap more than
  once and set the overflow flag repeatedly; it keeps the walk.
- **`ZRET`.** A compare reset only matters when a compare occurs, so it is
  covered by the same check.

The fast path touches nothing but the counter, so `EQUF`, `OVFF`, `INTF`,
`pulse_restore`, and the returned IRQ mask are bit-identical. Fractional clocks
(`EXTC` dotclock 11/7, `PSCL` `/8`) and the `GATF`/`GATM` gates run before this
point and are untouched. Reference: `ps1_docs/system/timers.md`.

Alternative rejected: raising `MACHINE_DEVICE_BATCH_CYCLES`. It reduces call
frequency but makes each walk longer, so it moves cost rather than removing it,
and it coarsens the hblank/vblank granularity the gates see.

## Decision: nearest texture sampling by default

The four-tap sample is not an emulated GPU behavior — `emulator/gpu` requires a
single texel per pixel — and it is also wrong in a way that is hard to see: it
averages *before* modulation and semi-transparency, so blended edges pick up
colour that the hardware never produced. It costs 4x the fetch work because each
tap repeats the depth branch, the texture-window mask, and (for 4/8-bit) a CLUT
read.

The option stays, because someone may prefer the smoothed look, but it is now
opt-in. Moving it to the presentation stage was considered and does not pay:
`platform/display` requires whole-number scaling, so filtering would have to
happen at base-image resolution, which is the same 122,880 pixels per field — no
cheaper than today, just in a different place. Real smoothing belongs in a
presentation shader at window resolution, which is the GPU-API decision recorded
as future work, not part of this change.

## Consequences

- Default picture is slightly sharper for anyone who never passed `--filter`.
- The golden-image GPU suite is unaffected: it never sets `filter_bilinear`, so
  it already compared nearest output.
- `--filter bilinear` remains a known 33% cost and is documented as such in the
  help text ordering.

## Validation

- `ctest --test-dir out/build/x64-windows -R psx`: 18/18 pass.
- PeterLemon CPU manifest: 29/29 pass.
- Exactness: the title-screen pixel-tag dump at field 6000 is byte-identical
  before and after the timer change, which no counter or flag divergence would
  survive (the tag image depends on which command wrote each pixel in a live
  game frame).
- Throughput: 72.5 -> 95.6 fields/s on the same field range, with filtering off.

## Post-change profile

Same scene, same method, after both changes (767 samples, 10.5 ms per field):

| entry | share | before |
| --- | --- | --- |
| `sample_texel` | 20.7% | 22.9% + 10.5% bilinear body |
| `execute_cached` | 19.2% | 7.9% |
| `cpu_run_block` | 16.3% | 6.7% |
| `write_span_textured` | 14.3% | 8.3% |
| `cpu_run_until` | 7.0% | 3.5% |
| `timers_step` | **4.6%** | **27.0%** |
| `cdrom_step` + `cdrom_deliver_response` | 3.2% | 1.4% |

```
  CPU interpreter  ~47%
  rasterizer       ~36%   (20.7% single-texel fetch, 14.3% span write)
  timers           4.6%
  CD-ROM           3.2%
```

The timer loop did what the model predicted. The filter did not: a single tap
still costs about 18 ns per pixel, because the 8-bit CLUT path is two dependent
VRAM reads with poor locality, so removing three taps saved 2.1 ms of the 5.9 ms
raster total rather than the 3.9 ms a pure tap-count model implies. Worth
knowing before anyone reaches for SIMD.

The interpreter is now the largest single cost. It is doing its job at roughly
6 ns per guest instruction, but at 47% of the frame it is what a GPU renderer
would have to beat to matter, and the rasterizer at 36% is the part whose
remaining cost is concentrated in per-pixel CLUT/decode work.

