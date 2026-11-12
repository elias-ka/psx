# Proposal

## Why

Booting the real BIOS drags psx2 into undocumented kernel, CD-ROM, and interrupt
behavior just to reach a game. The project is a high-level emulator: it needs to
boot PS-EXEs and games, not reproduce the BIOS. The existing `--exe` loader
already jumps to a PS-EXE entry point, but it still needs a BIOS for the heap,
the A0/B0/C0 vectors, and TTY output.

## What Changes

- Add a built-in **HLE BIOS** call layer that intercepts A0/B0/C0 calls at the
  vector addresses and implements the common services in C++: heap
  (`InitHeap`/`malloc`/`free`), string/memory helpers, TTY/`printf`, cache
  flush, exit, basic event/thread stubs, and GPU wrappers.
- Make `--exe` fully standalone: boot a PS-EXE without a BIOS image and without
  running the BIOS boot animation.
- Keep the real-BIOS path optional. When a BIOS is supplied, the existing boot
  remains available; when it is omitted, the HLE layer is used.
- Report unimplemented BIOS calls with vector, function id, and arguments, then
  halt deterministically instead of executing zeroed memory.
- Switch the CPU test harness to HLE when no BIOS is supplied. The GPU harness
  already runs without a BIOS.
- Explicitly out of scope: ISO/disc images, CD-ROM emulation, SPU audio, pad and
  memory-card protocols, SONY/SCE logo fidelity, and faithful BIOS internals.

## Capabilities

### New Capabilities

- `emulator/hle-bios`: built-in BIOS services for direct PS-EXE boot, including
  heap, TTY, cache, exit, event/timer basics, and deterministic handling of
  unimplemented calls.

### Modified Capabilities

- `testing/cpu-harness`: the harness no longer requires a BIOS image; it uses
  the HLE BIOS when no image is supplied.

## Impact

- New `src/v2/hle_bios.h`, `src/v2/hle_bios.cpp`; state owned by `Machine`.
- `src/v2/machine.cpp`, `src/v2/machine.h`: A0/B0/C0 dispatch and VBlank event
  signaling.
- `src/v2/main.cpp`: `--exe` starts without a BIOS.
- `src/v2/test_harness.cpp`: HLE boot path and TTY integration.
- `src/v2/CMakeLists.txt`: new sources.
- `openspec/specs/emulator/hle-bios/` and the `testing/cpu-harness` delta.
- References: `ps1_docs/kernelbios/function-summary.md` for function ids and
  `ps1_docs/kernelbios/event-functions.md` for event semantics.
