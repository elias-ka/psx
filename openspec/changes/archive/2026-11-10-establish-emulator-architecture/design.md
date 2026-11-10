# Design

## Context

See `proposal.md` for motivation and the four delta specs for behavior. The v2
foundation is committed and already follows a data-oriented style: `Arena`,
`Str`, and the `os_*` interface are plain structs and free functions.

This design adds the first emulator spine: a machine container, a hybrid memory
bus, an R3000A interpreter, and a CPU-only BIOS/TTY test harness. It also fixes
the internal structure that future CPU and device work will follow.

Constraints from `AGENTS.md`:

- plain structs with public fields; free functions with explicit context;
- no inheritance, virtual dispatch, pimpl, `std::unique_ptr`, or
  `std::function` in the core;
- no C++ exceptions or RTTI;
- arena-owned contiguous data, no per-access allocation;
- data-driven dispatch tables for bus regions and CPU opcodes.

## Goals / Non-Goals

**Goals:**

- Give the emulator a small, explicit set of data structures that later
  subsystems extend without rewriting the spine.
- Keep the RAM/BIOS/scratchpad paths pointer-cheap while giving I/O a single
  width-aware dispatch point.
- Make CPU bring-up testable through TTY output before any GPU work.
- Keep the data layout stable enough to add explicit save-state serialization
  later without dumping arena memory.

**Non-Goals:**

- GPU rendering, VRAM, SPU, CD-ROM, MDEC, and GTE arithmetic.
- Cycle-accurate instruction or bus timing.
- PeterLemon visual tests until a GPU exists.
- Save-state implementation in this phase.
- Any change to the frozen v1 emulator.

## Decisions

### Data-oriented module layout

New v2 translation units:

```text
src/v2/machine.h/.cpp       Machine lifetime, arena split, reset
src/v2/bus.h/.cpp           address decode, memory regions, I/O dispatch
src/v2/cpu.h/.cpp           R3000A state, decode, execute, exceptions
src/v2/test_harness.h/.cpp  PS-EXE loading, TTY capture, test results
src/v2/main.cpp             thin CLI wiring
```

Headers include `base.h` and expose plain structs plus free functions. There
are no base classes, no virtual destructors, and no implementation-hiding
pimpls. A module owns data; functions operate on that data.

Alternatives considered:

- A `Device` base class with virtual read/write. Rejected because it adds
  pointer-chasing and per-device allocation to every bus access.
- A `System` pimpl like v1. Rejected because it hides the data layout and adds
  an indirection the emulator does not need.

### Machine owns two arenas

```cpp
struct Machine {
    Arena *persistent;   // all long-lived emulated state
    Arena *frame_scratch; // reset at the start of every frame

    Bus bus;
    Cpu cpu;
    // device structs and pointers follow
};
```

`Machine` itself and its long-lived arrays come from the persistent arena. RAM,
BIOS, scratchpad, register arrays, region tables, and future device state are
allocated once at startup. The frame scratch arena is a separate reservation
and is cleared at frame start.

Reset restores CPU, bus, and device state to power-on values but keeps the
arenas and allocated capacity. Save states will later serialize fields
explicitly; they will not copy raw arena bytes.

Alternatives considered:

- Per-subsystem arenas. Rejected for now because cross-device pointers and reset
  ordering become harder to reason about.
- Raw arena snapshots for save states. Rejected because pointer-rich structures
  and future variable-size data make the layout unstable.

### Hybrid bus

```cpp
struct Region {
    u32 base;
    u32 size;
    BusReadFn read;
    BusWriteFn write;
    void *ctx;
};

struct Bus {
    u8 *ram;
    u8 *bios;
    u8 *scratch;
    Region io[16];
    iz io_count;

    u32 ram_mask;
    u32 bios_mask;
    WriteQueueEntry write_queue[4];
    u8 write_queue_count;
};
```

Access path:

```text
CPU virtual address
  --> normalize KUSEG/KSEG alias to physical address
  --> RAM / BIOS / scratchpad: pointer + offset fast path
  --> I/O region table: width-aware handler
  --> otherwise: bus error
```

The region table uses function pointers rather than virtual methods. Handlers
receive the device context, an offset, and the access width. Partial-word MMIO
and the write queue are centralized in the bus so device handlers do not
reimplement them.

Alternatives considered:

- A flat page table. Rejected for this phase because the PS1 map is small and
  the region table is easier to audit; a page table can be added later behind
  the same access functions.
- A per-width if-chain like v1. Rejected because every device would need edits
  in three read and three write paths.

### CPU state and dispatch

```cpp
struct Cpu {
    u32 gpr[32];
    u32 cop0[16];
    u32 hi;
    u32 lo;
    u32 pc;
    u32 next_pc;
    u32 branch_target;
    bool branch_pending;
    bool in_delay_slot;
    PendingLoad pending_load;
};
```

`cpu_step(Cpu *, Bus *)` performs one instruction: fetch, decode, execute, then
commit any pending load and advance the PC. Branch delay slots and load delay
are explicit fields in the CPU struct. Opcode dispatch is a static table of
free functions, mirroring the bus region table.

COP0 exceptions are handled by a single helper that updates SR/CAUSE/EPC and
vectors to the documented handler. Cache isolation is checked before stores
reach the bus.

Cycle-accurate timing is deliberately absent in this phase. The CPU advances
one retired instruction at a time; tests that assert exact cycle counts are
excluded until the timing model exists.

### CPU test harness

The harness boots the user-provided BIOS until the PS-EXE sideload hook used by
v1 (`0x80030000`), then loads the selected test EXE and runs it. TTY characters
are captured at the BIOS output hooks already used by v1. The harness compares
captured lines with the test's `psx.log` and reports pass or fail.

The harness takes a manifest of CPU test name, PS-EXE path, and expected log.
The repository does not vendor BIOS images or prebuilt test binaries; test EXEs
come from `ps1-tests` releases or a local psn00bsdk build. Only the CPU test
area is wired in; GPU/SPU/CD tests stay out of the default set.

A fixed instruction budget turns hangs into timeouts. The runner exits
successfully only when every selected test passes.

Alternatives considered:

- A full CD-ROM/shell boot to load tests. Rejected for the first slice because
  it adds device emulation unrelated to CPU bring-up.
- A debug MMIO port with patched test binaries. Rejected because the user wants
  TTY output from the existing tests.

## Risks / Trade-offs

- **BIOS boot is a large prerequisite** → Use the sideload hook and keep the
  boot path minimal; fail clearly if the BIOS does not reach the hook. Split
  BIOS/device stubs into small tasks.
- **The sideload hook may vary by BIOS version** → Start with the v1 hook and
  keep it configurable in the harness; document the known-good BIOS.
- **TTY capture through BIOS hooks is brittle** → Keep the hooks in one small
  table and cover them with harness tests.
- **Cycle timing is missing** → Exclude `cpu/access-time` and any cycle-count
  assertions from the first test set; add timing in a later change.
- **Partial-word MMIO and the write queue are subtle** → Centralize both in the
  bus and add focused tests from `ps1_docs/system/partialwordwrites.md` and
  `ps1_docs/system/memorymap.md`.
- **`void *ctx` weakens type safety** → Keep region contexts to a small closed
  set of device structs and validate region registration at startup.
- **CPU scope is large** → Grow the opcode table test-by-test; keep the first
  milestone to the instructions exercised by the selected CPU tests.
- **Test binaries are not vendored** → Provide a manifest and a documented way
  to populate the test binary directory from releases or a local build.
- **Raw save-state dumps would break** → Design fields explicitly now and defer
  serialization until a later change.
