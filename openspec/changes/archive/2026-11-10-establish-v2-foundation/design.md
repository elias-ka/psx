# Design

## Context

The v2 foundation is already implemented in `src/v2/` and covered by a small
CTest target. This change captures the behavior that exists, so future
subsystems have a stable contract before CPU, GPU, and memory-map work begins.
See `proposal.md` for motivation. The relevant behavior specs are
`specs/core/arena`, `specs/core/strings`, `specs/core/diagnostics`, and
`specs/platform/memory`.

The foundation must remain allocation-free outside its arenas, compile with
exceptions and RTTI disabled, and avoid platform headers in generic code.

## Goals / Non-Goals

**Goals:**

- Keep arena creation and teardown to one virtual-memory reservation each.
- Make temporary lifetimes explicit and hard to leak.
- Keep `Str` cheap to copy and usable without allocation.
- Keep diagnostics usable in both debug and release builds.
- Isolate all Win32/POSIX memory code in one translation unit per platform.
- Keep the foundation fast to compile and free of template-heavy abstractions.

**Non-Goals:**

- Emulator subsystems: CPU, GPU, SPU, CD-ROM, timers, DMA, and bus.
- `Buf`, dynamic arrays, maps, and other containers.
- File loading for BIOS, ROM, or disc images.
- Thread-local arenas or a global scratch allocator.
- Performance tuning beyond avoiding obvious allocation and commit overhead.
- Any change to the frozen v1 emulator.

## Decisions

### Arena header lives in the reservation

`arena_create` reserves one address range and places the `Arena` struct at its
start. The returned pointer is inside the mapping, so creation needs no
separate heap allocation and `arena_destroy` releases the mapping directly.

Alternatives considered:

- Heap-allocate an `Arena` header and keep the reservation separate. Rejected
  because it adds an allocation and a second lifetime to manage.
- Return an arena by value with a separate region header. Rejected for now;
  the current model keeps ownership obvious and cannot be copied accidentally.

Consequence: arenas cannot be copied or moved by value, and the header offset
must stay large enough for the `Arena` struct.

### Commit on demand in grains

The reservation starts with one committed page. `arena_push` commits additional
page-aligned grains when the requested allocation exceeds committed space. The
commit target is computed in reservation-relative space so the committed start
address stays page-aligned even when the grain is not a power of two.

Alternatives considered:

- Commit the whole reservation at creation. Rejected because it defeats the
  point of reserving large address ranges cheaply.
- Rely on page faults to commit implicitly. Rejected because the platform layer
  needs explicit commit semantics and predictable failure handling.

Consequence: each arena carries a commit grain; callers can size it for their
expected allocation pattern.

### Macro allocators instead of allocation templates

`push_array`, `push_struct`, `push_bytes`, and their no-zero variants expand
`sizeof` and `alignof` at the call site. No allocation templates are
instantiated, which keeps compile time and code size down.

Alternatives considered:

- A `template <typename T> T *alloc(Arena *, iz count)` helper. Rejected for
  now because the project wants to avoid template proliferation.

Consequence: allocation call sites must name the type in the macro, and the
core does not provide a general container abstraction yet.

### `Str` is a non-owning view

`Str` stores a byte pointer and a signed length. It does not own memory, does
not null-terminate, and supports construction from string literals without
allocation. Arena-backed helpers (`str_clone`, `str_concat`, `str_join`,
`str_to_cstr`) materialize bytes when ownership is required.

Alternatives considered:

- An owning string type. Rejected because most strings in an emulator are
  borrowed slices of ROM, BIOS, or arena-backed text.
- `std::string_view` throughout. Rejected to keep the foundation free of
  heavier standard-library dependencies and to preserve a mutable data pointer
  for arena writes.

Consequence: callers must not write through a `Str` that aliases read-only
storage, and views must not outlive their backing storage.

### Scratch guards use RAII without exceptions

`ScratchGuard` saves an arena position on construction and restores it in its
destructor. It is non-copyable and non-movable so it cannot escape its scope.
Destructors still run at scope exit with exceptions disabled.

Alternatives considered:

- Only expose `scratch_begin` / `scratch_end`. Rejected because forgetting the
  end call is a common lifetime bug.
- Use a scope-exit template helper. Rejected to keep templates out of the
  foundation.

Consequence: guards must unwind last-in-first-out and must not outlive their
arena.

### Platform code is split by translation unit

`base.h` declares the `os_*` memory interface. `win32_base.cpp` and
`posix_base.cpp` implement it, and CMake compiles exactly one of them. Generic
foundation code contains no platform system headers and no platform
preprocessor branches.

Alternatives considered:

- Keep `#if defined(_WIN32)` blocks in one `base.cpp`. Rejected because platform
  details spread through the core and make the file harder to audit.
- Put platform implementations in headers. Rejected because system headers and
  implementation changes would leak into every includer.

Consequence: adding a platform means adding a translation unit and a CMake
branch, not editing generic code.

### Diagnostics are explicit about build mode

`CHECK` is always enabled, `DCHECK` is compiled out under `NDEBUG`, and
`NOTREACHED` always aborts. Failures report file, line, and condition text. The
failure path uses plain C output to keep `<print>`/`<format>` out of the core.

Alternatives considered:

- Use `assert` directly. Rejected because it cannot express always-on checks
  separately from debug-only invariants.
- Use a logging framework. Rejected because it adds a dependency and allocation
  to the failure path.

Consequence: `DCHECK` expressions must not have side effects, and release builds
intentionally omit debug-only validation.

## Risks / Trade-offs

- **Use-after-destroy or guard outliving its arena** → Keep arena ownership
  explicit, document the lifetime rules, and keep scratch guards non-movable.
- **Writing through a `Str` backed by read-only bytes** → Treat views as
  read-only unless the backing storage is known writable; use arena helpers
  before mutation.
- **POSIX path is untested on the current machine** → Add a POSIX build job or
  compile check before relying on it; keep the implementation small and
  symmetric with Win32.
- **Commit grain defaults may not fit every subsystem** → Grains are per-arena
  parameters; tune them when a subsystem's allocation profile is known.
- **Virtual address space exhaustion on constrained targets** → Reservations are
  virtual, not physical; keep default reserve sizes modest and size persistent
  arenas per subsystem.
- **`DCHECK` side effects disappear in release** → State the rule in
  `AGENTS.md` and keep side effects out of check expressions.
- **`<print>` availability differs across standard libraries** → The core uses
  C output; formatters remain confined to tests and cold paths.
