# Design

## Context

See `proposal.md` — Why. Current behavior:

- `psx_exe_load` in `test_harness.cpp` copies the payload and sets `gp`, `sp`,
  and the entry PC, but the machine normally boots the real BIOS first.
- `--exe` already creates a machine with no BIOS and jumps to the entry, but
  A0/B0/C0 are zeroed RAM, so a PS-EXE that calls BIOS output, heap, or events
  runs off into zeros.
- `tty_poll_bios` observes the BIOS TTY by checking `pc == 0xA0` and
  `t1 == 0x3C`; test ROMs rely on that hook.
- The CPU test harness boots the BIOS to `0x80030000`, which is slow and ties
  the tests to BIOS boot behavior. The GPU harness already runs without a BIOS.

## Goals / Non-Goals

Goals:

- Boot and run PS-EXEs with no BIOS image, using a small HLE service layer.
- Keep the harness and frontend behavior unchanged from the caller's view.
- Halt with a clear diagnostic when a guest needs an unimplemented service.

Non-goals:

- ISO/disc loading, CD-ROM, SPU, pad, or memory-card services.
- Full libc/printf compatibility or BIOS call fidelity.
- Replacing the optional real-BIOS path.

## Decisions

### Intercept the vectors in the machine loop

Dispatch when the CPU is about to execute `0xA0`, `0xB0`, or `0xC0`: read the
function id from `t1`, call the HLE service, write the result to `v0`, and
resume at `ra`. Do not write stubs into guest RAM.

Alternative considered: install small guest stubs at the vectors. Rejected
because the dispatch still needs a host hook, and stubs would add guest-visible
code that the HLE layer does not need.

### Plain machine-owned state

`HleBios` is a POD in `Machine`: heap base/end/next, a fixed event table, TTY
pointer, halt/exit flags, and a pending-wait event. No host heap, no dynamic
containers. Services are free functions taking `Machine*`.

### Bump allocator for guest heap

`InitHeap` records the guest range; `malloc` aligns and bumps; `free` is a
no-op for now. This satisfies early boot and test ROMs. A free list can be
added when a game actually reuses memory; premature complexity is not worth it.

### VBlank wait parks the CPU

`WaitEvent` on the VBlank event parks the CPU instead of returning immediately:
the machine step keeps advancing the GPU/DMA/CD-free device set until the field
ends, then returns `v0` to the caller's `ra`. This makes real wait loops work
without executing guest spin code during the wait.

Alternative considered: return immediately and let the guest spin. Rejected
because it burns guest instructions and does not model a blocking wait.

### TTY and formatted output

The HLE layer writes into the `Tty` buffer already owned by the harness or
frontend. `printf` supports the subset the tests use: `%d`, `%u`, `%x`, `%c`,
`%s`, `%%`, with optional width ignored. Unsupported escapes print literally.

### Optional real BIOS

When a BIOS image is supplied, the existing boot path runs and the HLE layer is
inactive. When it is absent, `--exe` and the test harness use HLE. This keeps
current validation intact while making BIOS-free boot the default for EXEs.

## Risks / Trade-offs

- **Unimplemented calls stop games early** → print the vector, id, and arguments
  so the next service can be added from evidence; do not silently return zero.
- **Bump-only heap exhausts in long sessions** → note the limitation; add a free
  list when a concrete game needs it.
- **printf subset differs from libc** → keep output diagnostics additive and do
  not rely on formatting escapes beyond the test set.
- **Event semantics are approximate** → signal only the documented VBlank event
  and treat other events as immediate/no-op until a game needs more.

## Migration Plan

No data migration. Existing BIOS-based runs keep working; omitting the BIOS
switches to HLE. Roll back by removing the dispatch and restoring the BIOS
requirement in the harness.

## Open Questions

- Which additional BIOS calls a real game needs after it boots is unknown; the
  unimplemented-call diagnostic answers this per game.
