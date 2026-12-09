# Design

## Context

Findings come from the audit recorded in the proposal. Current state:
`cmake/CompilerWarnings.cmake` enables `/W4` and `-Wall -Wextra
-Wconversion` etc. but neither `/WX` nor `-Werror` appears anywhere;
`psx_debug_state_check` exists as a non-default custom target
(`src/CMakeLists.txt`) that neither CI nor `ctest` invokes; the schema
spec (`platform/debug-state`, "Schema completeness is checked") already
requires the check to fail on stale output — this change wires it into the
suite rather than changing the requirement. The idle-listener speed rule
in `platform/debug-server` ("An idle debug listener does not slow
emulation") already exists; the unconditional trace callback
(`debug_server.cpp:1163`) is an implementation gap against it, fixed here
without a spec delta.

Hardware constants named here follow `ps1_docs/cpu/cpuspecifications.md`
(bus costs), `ps1_docs/system/memorycontrol.md` (DMA addressing), and
`ps1_docs/system/dma.md`; naming only, values unchanged and already pinned
by `test_base.cpp` bus-cost tests.

## Goals / Non-Goals

**Goals:**

- Every item in the proposal lands as its own small commit that builds and
  passes the relevant tests on its own (per AGENTS.md git rules).
- Zero guest-visible behavior change: same register values, timings,
  command results, and presented frames.

**Non-Goals:**

- No hot-path algorithmic work (JIT resume, raster edges, DMA batching) —
  that is `hot-path-performance`.
- No file splits or dispatch unification — that is `structural-refactors`.
- No formatter configuration or tree-wide reformat (AGENTS.md: no
  formatter is configured; match surrounding style, don't reformat
  untouched code).
- No new tests for hardware behavior in `psx_test` beyond the existing
  pinned constants; validation is via the ROM suites.

## Decisions

### Warnings-as-errors is opt-out, default-on only in the Release preset

Add `option(PSX_WERROR ...)` defaulting OFF, turned ON by the
`x64-windows`/`x64-linux` configure presets (applied per-target in
`psx_set_compile_options`, same place as the optimization flags, so cache
state cannot silently disable it in CI). Alternative considered: always-on
`/WX` — rejected because a developer iterating locally on an unrelated
change would be blocked by a pre-existing warning in an untouched file;
the preset default still gates CI and release builds.

### Dead fields are deleted, then the schema is regenerated in the same commit

Duplicate mirrors (`vol_left_reg`, `Gpu::copy_pixels`, ...) are removed
from the structs and `tools/gen_debug_state.py` output regenerated in the
same commit, so the new `ctest` schema check passes immediately.
Alternative considered: keep the fields and merely stop writing them —
rejected, they are the clutter being removed and the schema completeness
requirement would keep exposing stale duplicates. The debug-path removals
are documented in the proposal as an accepted internal-interface break.

### Page-table rebuilds are deferred during registration

`bus_rebuild_pages` gains a suppression counter/flag (`bus_register`
during `machine_create` registration does not rebuild); one rebuild runs
after the last registration. `bus_reset` still rebuilds exactly once.
Alternative: split registration into two phases — rejected as more invasive
for the same result. Tables keep zero-initializing allocation for now
(rebuild zeroes them anyway); switching to `push_array_no_zero` is left to
`hot-path-performance` where startup cost is measured, to keep this change
behavior-identical.

### `Cdrom` holds `Disc const*`, lifetime owned by the host

`Launch` already owns the loaded `Disc` for the machine's lifetime;
`cdrom_init` stores the pointer (matching how `MachineConfig::disc` is
already a pointer) and all `cdrom->disc.` accesses become
`cdrom->disc->.`. `cdrom_reset` then memsets the `Cdrom` struct directly
with no copy-out/copy-back. Trade-off: `Cdrom` can in principle dangle if
a host destroys the disc early — mitigated by documenting the lifetime
requirement on `machine_create`, same contract every other embedded
device pointer already relies on. Alternative (shared ownership via arena
registration) rejected: unnecessary machinery for a single-owner host.

### Trace callback installs lazily

`debug_server_create` no longer sets `machine->debug_trace`
unconditionally. The callback is installed when a JSON client attaches and
a trace is requested, and cleared on detach/destroy (the clear path at
destroy already exists). RSP mode never installs it. This restores the
spec'd invariant that an idle listener costs nothing per I/O access.
Scope note: converting the region parameter from `char const*` to an enum
is deferred to `structural-refactors` to keep this change mechanical.

## Risks / Trade-offs

- [Enabling `/WX` surfaces pre-existing warnings in tree] → First commit of
  the change is the flag only; fix any surfaced warnings in separate
  preceding commits so the flag commit itself is green. If a warning class
  proves too noisy (`-Wconversion` is the candidate), demote that one
  warning for the `PSX_WERROR` configuration rather than dropping the gate.
- [Schema regeneration churn obscures the dead-field diff] → Regenerate in
  the same commit as the field deletions; the `.inc` diff is mechanical
  and the new `ctest` check proves freshness.
- [`Disc const*` lifetime misuse by a future host] → Documented on
  `machine_create`; existing tests/hosts all keep the disc alive in
  `Launch`.
- [Lazy trace install misses accesses between attach and trace request]
  → Install happens at attach time when trace is armed in the same
  request; accesses before attach were previously written into a ring
  nobody read in RSP mode anyway.

## Migration Plan

No migration: no saved-state, file-format, or CLI compatibility is
affected. Rollback is per-commit revert; each commit is independently
green. The only user-visible effect is CI failing on warnings/stale
schema, which is the point.
