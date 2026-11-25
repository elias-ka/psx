# psx

PlayStation 1 emulator, C++23.

## Repository layout

- `src/common/`, `src/core/`, `src/main.cpp` — the original emulator (`psx`).
  Treat this as frozen. Do not modify it unless a task explicitly asks for v1
  changes.
- `src/v2/` — the ground-up rewrite (`psx2`). New emulator work belongs here.
- `openspec/` — specs for intended emulator behavior and in-flight changes.
- `.opencode/` — generated OpenSpec skills and commands for OpenCode.
- `ps1_docs/` — local read-only psx-spx hardware reference (gitignored). Do not
  edit it or add it to the build.
- `externals/` — third-party dependencies pulled through CPM.
- `cmake/` — shared CMake helpers (compiler warnings, CPM bootstrap).

## Emulation level

psx2 is a **high-level emulator**. The goal is to boot and run games, not to
reproduce every hardware or BIOS detail.

- Optimize for observable boot/game progress. Stop emulating a subsystem once
  the visible behavior works.
- Disc games boot through the real BIOS shell: the BIOS reads `SYSTEM.CNF`,
  initializes the CD-ROM, loads the boot executable, and starts it. A host
  `--exe` and the test ROMs use the PS-EXE sideload hook. Do not add
  game-specific boot shims; fix the hardware behavior the guest uses.
- Do not reverse-engineer or emulate BIOS internals (kernel exception/TCB
  handling, scheduler, CD command/IRQ protocol, memory-card protocols). Emulate
  the CPU and the devices/commands the booted software actually uses.
- `ps1_docs/` is reference material, not a mandate. Use it to understand
  behavior; do not turn every documented register or timing into a task.
- Validate with the BIOS/game/test ROMs and visible output. Cycle accuracy,
  per-word DMA timing, and undocumented edge cases are not goals.
- If a low-level investigation starts costing more than the high-level
  alternative, switch to the high-level approach and record the trade-off.

## Build and test

Windows presets require an MSVC developer environment; run them from a Visual
Studio developer prompt.

```sh
cmake --preset x64-windows
cmake --build --preset x64-windows-rel --target psx2 psx2_test psx2_test_cpu psx2_test_peterlemon
ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure
./out/build/x64-windows/src/v2/psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt
```

Linux:

```sh
cmake --preset x64-linux
cmake --build --preset x64-linux-rel --target psx2 psx2_test psx2_test_cpu psx2_test_peterlemon
ctest --test-dir out/build/x64-linux -R psx2 --output-on-failure
```

The old emulator is still built as the `psx` target. Disable v2 with
`-DPSX_BUILD_V2=OFF` if needed.

## Testing

- Unit tests are only for foundation/library code such as `Arena`, `Str`,
  diagnostics, and platform memory.
- Do not add CPU, bus, machine, GPU, or other hardware unit tests. Validate
  hardware behavior with the test ROMs.
- PeterLemon `CPUTest/CPU` is the primary CPU regression suite; run it with
  `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`.
- JaCzekanski TTY tests remain for BIOS/TTY coverage under `psx2_test_cpu`.
- Keep `psx2_test` focused on library behavior.

## Spec workflow

This project uses OpenSpec. `openspec/` is the source of truth for intended
behavior and in-flight work.

- `openspec/specs/` — current main specs (requirements and scenarios).
- `openspec/changes/` — in-flight changes with proposal, spec delta, design,
  and tasks.
- `openspec/changes/archive/` — completed changes.
- `.opencode/skills/openspec-*` and `.opencode/commands/opsx-*` — generated
  workflow entry points; do not edit by hand.

Capabilities live under `openspec/specs/<domain>/<name>/`. The foundation
establishes `core/arena`, `core/strings`, `core/diagnostics`, and
`platform/memory`.

For non-trivial work, propose a change before implementing:

```text
/opsx-propose <change-name>
```

Then implement from its tasks:

```text
/opsx-apply
```

Archive the change when complete:

```text
/opsx-archive
```

Keep the active change's tasks current, and archive the change when the work is
complete.

## Reasoning and delegation

The reasoning level is chosen by whoever launches the session or subtask, not
by the agent mid-turn. Pick it up front:

- `low` for simple, mechanical work: locating files, reading code, renames,
  small edits, running builds/tests, and summarizing output.
- `high` for design, hard debugging, architecture, hardware-behavior questions,
  and multi-file changes.
- Prefer several short sessions over one long high-reasoning session. A long
  session that mixes trivial and hard steps mostly pays for the trivial ones.

Delegation:

- Split work into a small number of independent tasks (roughly two to four),
  not one task per file.
- Delegate read-only work: codebase investigations, `ps1_docs/` and spec
  summaries, and reviews. The parent combines the results and makes the
  decisions; children report observations, not edits.
- Never let two agents edit the same files. For parallel implementation, give
  each agent its own worktree and a disjoint set of files or capability.
- Prefer one writer plus several readers over several writers. If a task splits
  cleanly into independent capabilities, those can each own a worktree and
  merge at the end.

## Git

Commits must be small and frequent. Large, multi-purpose commits are the
default failure mode; do not add to it.

- Commit each logical change as soon as it builds and the relevant tests pass.
  Do not wait for the whole task, change, or spec to finish.
- One commit, one purpose. Do not mix unrelated fixes, refactors, formatting,
  and behavior changes in the same commit.
- Keep refactors separate from behavior changes so either can be reverted on
  its own.
- Prefer several small commits over one squashed commit. A commit should be
  easy to describe in one short imperative line.
- Commit before switching tasks, before handing work to another agent, and
  before leaving a worktree.
- Do not commit generated output, build artifacts, or `ps1_docs/`.

## PS1 hardware reference

`ps1_docs/` is a local copy of the psx-spx documentation and is the
authoritative reference for PS1 hardware behavior. It is reference data only:
do not edit it, reformat it, or add it to the build.

Read only the pages relevant to the current task; do not scan the whole tree.
Start with the subsystem index when one exists.

| Area | Entry point |
| --- | --- |
| Memory map, interrupts, DMA, timers | `ps1_docs/system/` |
| CPU, GTE, MDEC | `ps1_docs/cpu/` |
| GPU, VRAM, commands, timings | `ps1_docs/gpu/` |
| SPU | `ps1_docs/spu/` |
| CD-ROM and disc formats | `ps1_docs/cdr/` |
| Controllers and memory cards | `ps1_docs/sio/` |
| BIOS and kernel behavior | `ps1_docs/kernelbios/` |
| Expansion port and cheat devices | `ps1_docs/pio/` |

Useful starting points:

- `ps1_docs/system/memorymap.md` for address ranges.
- `ps1_docs/system/iomap.md` for memory-mapped registers.
- `ps1_docs/hardwarenumbers.md` for clocks and fixed constants.
- `ps1_docs/gpu/index.md`, `ps1_docs/kernelbios/index.md`, and
  `ps1_docs/sio/controllersandmemorycards/index.md` for those subsystems.

When implementing or debugging a hardware subsystem:

1. Read the matching page(s) first and note registers, command lengths, and
   timing assumptions.
2. Name constants and bit layouts after the documentation.
3. Cite the doc path near non-obvious hardware details, for example
   `// ps1_docs/gpu/render-polygon-commands.md`.
4. Add tests for documented fixed behavior such as memory-map ranges, command
   sizes, and register masks.
5. Prefer the docs over recollection. If they are ambiguous or conflict with
   observed behavior, note the discrepancy rather than silently guessing.

Skip the `.svg` diagrams unless a visual is actually needed.

## v2 conventions

- Types, structs, unions, and enums are `PascalCase`.
- Functions, methods, variables, and members are `lower_case` (snake_case).
- Constants and macros are `UPPER_CASE` where practical; allocation helpers such
  as `push_array` intentionally read like functions.
- Prefer plain functions and data over templates. `base.h` keeps three small
  template families: `Str`'s string-literal constructor, the arena lifetime
  helpers (`arena_detail::start_*`), and `defer_detail::ScopedDefer`. Keep it
  that way unless there is a strong reason.
- Memory is arena-based:
  - Create long-lived allocators with `arena_create`; release them with
    `arena_destroy`.
  - Use `push_array`, `push_struct`, `push_bytes`, and `arena_push` instead of
    `new`, `malloc`, or `std::vector`.
  - The `push_*` helpers start object lifetimes; do not add placement new or
    raw `reinterpret_cast` construction on top of them.
  - Use `ScratchGuard` (or `scratch_begin`/`scratch_end`) for temporary
    allocations. Guards are non-copyable/non-movable and must not outlive
    their arena.
  - Use `DEFER(...)` for non-arena resources such as `FILE*`, OS handles, and
    SDL objects. Declare the guard after the objects it uses, keep control flow
    out of the body, and do not put two guards on one source line. `goto` is not
    the house cleanup style.
- `Str` is a non-owning read-only byte/text view (`char const*` plus length).
  Use `str_clone`, `str_concat`, and `str_join` when bytes must live in an
  arena.
- Use `mem_copy`, `mem_move`, `mem_set`, and `mem_zero`; plain `memcmp` for
  comparisons.
- Use `CHECK` for release-critical invariants (bounds, alignment, capacity, a
  dereference that would corrupt memory) and for cold host boundaries. Use
  `DCHECK` for pointer/parameter contracts in per-access functions such as bus,
  CPU, and device read/write/step paths; do not pay for a contract check on
  every access in release. Use `NOTREACHED()` for impossible paths. Do not use
  `<cassert>` or plain `assert` in v2.
- `std::print`, `std::println`, and `std::format` are fine for diagnostics,
  tests, CLI output, and other cold paths. Keep them out of the arena core and
  other hot paths so the foundation stays allocation-light and quick to build.
- `win32_base.cpp` and `posix_base.cpp` are the platform-specific translation
  units; CMake selects one. Keep OS headers there, not in `base.h`.

### Data-oriented core

The v2 core is data-oriented and must not use C++ exceptions or RTTI. Treat
this as a hard rule.

- Model state as plain structs with public fields, and keep behavior in free
  functions that take explicit context (`cpu_step(Cpu *, Bus *)`, not
  `cpu.Step()`).
- Do not use inheritance, virtual dispatch, pimpl, `std::unique_ptr`, or
  `std::function` in the core.
- Do not use C++ exceptions (`throw`, `try`, `catch`) or RTTI
  (`dynamic_cast`, `typeid`). Build v2 targets with exceptions and RTTI
  disabled.
- Keep hot data contiguous and arena-owned. Avoid per-access allocation and
  pointer-chasing.
- Use data-driven dispatch tables for bus regions, CPU opcodes, and device
  handlers.
- Prefer arrays and indices over object graphs.
- Write small functions that do one thing well, but do not fragment hot paths
  into trivial calls.
- Any deviation from these rules must be justified in the change's
  `design.md`.

## Attribution

Arena and string design is derived from skeeto/prospero (UNLICENSE) and
EpicGames/raddebugger (MIT). Preserve the attribution comments when adapting
code from those projects.

The hardware documentation in `ps1_docs/` comes from the psx-spx project. Keep
its upstream attribution intact.
