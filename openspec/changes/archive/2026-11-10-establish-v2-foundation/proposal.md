# Proposal

## Why

The v2 rewrite has a working foundation slice, but its behavior is only
documented in working notes and tests. Before adding emulator subsystems, the
project needs an agreed, durable specification for the memory allocator, string
views, diagnostics, and platform memory layer so future changes do not
accidentally break those guarantees.

## What Changes

- Capture the v2 foundation's intended behavior in OpenSpec specs.
- Define arena and scratch-scope guarantees: reservation ownership, commit on
  demand, alignment, growth, teardown, and temporary-allocation restoration.
- Define the non-owning string view contract and the arena-backed string
  helpers.
- Define the diagnostics contract for `CHECK`, `DCHECK`, and `NOTREACHED`.
- Define the platform memory interface implemented by the Win32 and POSIX
  translation units.
- Record the verification work needed to keep the foundation aligned with the
  specs. The implementation already exists; this change is primarily
  specification and verification, not new emulator functionality.
- No v1 changes.

## Capabilities

### New Capabilities

- `core/arena`: reserved-range bump allocation, commit-on-demand growth, and
  scratch scopes with guarded restore.
- `core/strings`: non-owning `Str` views, byte-wise comparison and search, and
  arena-backed clone/concat/join helpers.
- `core/diagnostics`: always-on `CHECK`, debug-only `DCHECK`, and
  `NOTREACHED` failure behavior.
- `platform/memory`: the platform-neutral reserve/commit/release interface and
  its Win32 and POSIX implementations.

### Modified Capabilities

None. No existing specs exist yet.

## Impact

- `src/v2/base.h`, `src/v2/base.cpp`
- `src/v2/win32_base.cpp`, `src/v2/posix_base.cpp`
- `src/v2/test_base.cpp`
- `src/v2/CMakeLists.txt` and the `psx2` / `psx2_test` targets
- `openspec/specs/` gains the four new capability specs when this change is
  archived
- No changes to the frozen v1 emulator and no new dependencies
