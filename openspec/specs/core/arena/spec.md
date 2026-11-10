# core/arena Specification

## Purpose

Provides owned virtual-address arenas with commit-on-demand growth and temporary scratch scopes, so emulator state has predictable lifetimes without per-object heap allocation.

## Requirements

### Requirement: Arena creation owns a reservation
Creating an arena SHALL reserve a virtual address range, commit an initial usable region, and return an arena that owns that reservation. Arena creation SHALL NOT use general-purpose heap allocation.

#### Scenario: Create an arena
- **WHEN** an arena is created with a reserve size and commit size
- **THEN** it reports position zero and can satisfy allocations up to its reserved capacity

#### Scenario: Tiny reserve is clamped
- **WHEN** an arena is created with a reserve smaller than the minimum layout
- **THEN** the arena still has usable committed space and can accept allocations

### Requirement: Allocation respects alignment
Arena allocation SHALL return storage aligned to the requested power-of-two alignment and advance the arena position by the padding plus the requested size.

#### Scenario: Aligned allocation
- **WHEN** a caller requests an allocation with 64-byte alignment
- **THEN** the returned address is a multiple of 64 and the position advances past the allocation

#### Scenario: Zero-filled allocation
- **WHEN** a caller requests zero-filled allocation of an array
- **THEN** every byte of the returned storage is zero before the caller writes to it

### Requirement: Growth commits on demand
An arena SHALL commit additional pages in its configured grain when an allocation exceeds currently committed space. It SHALL never commit beyond its reserved capacity and SHALL terminate with an out-of-memory diagnostic when capacity is exhausted.

#### Scenario: Allocation beyond initial commit
- **WHEN** an allocation requires more space than was initially committed
- **THEN** the arena commits more pages and returns writable storage

#### Scenario: Commit grain need not be a power of two
- **WHEN** an arena is created with a page-multiple commit grain that is not a power of two
- **THEN** growth remains page-aligned and the allocation succeeds

#### Scenario: Exhausting reserved capacity
- **WHEN** an allocation cannot fit in the remaining reserved capacity
- **THEN** the process terminates with an out-of-memory diagnostic

### Requirement: Scratch scopes restore position
The arena API SHALL expose the current position, allow restoring an earlier position, and provide a scratch scope that automatically restores the saved position when it ends. Scratch scopes SHALL nest in last-in-first-out order.

#### Scenario: Guard restores on scope exit
- **WHEN** a scratch guard is created and temporary allocations are made inside its scope
- **THEN** the arena position is restored when the scope exits

#### Scenario: Nested guards unwind in order
- **WHEN** scratch guards are nested and each allocates temporary storage
- **THEN** each guard restores the position saved by its own creation

#### Scenario: Clear resets the arena
- **WHEN** the arena is cleared
- **THEN** the position returns to zero and earlier allocations are no longer reachable through the arena

### Requirement: Teardown releases the reservation
Destroying an arena SHALL release its entire reserved virtual address range. Storage obtained from an arena SHALL be considered invalid after destruction.

#### Scenario: Destroy an arena
- **WHEN** an arena is destroyed
- **THEN** its reservation is released and it is safe to destroy a null arena
