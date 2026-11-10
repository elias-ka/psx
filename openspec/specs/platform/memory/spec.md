# platform/memory Specification

## Purpose

Defines the small platform-neutral memory interface used by arenas, so generic code can reserve, commit, and release virtual memory without containing platform-specific headers or preprocessor branches.

## Requirements

### Requirement: Platform memory interface
The foundation SHALL expose operations for querying the system page size, reserving a virtual address range, committing a range within a reservation, and releasing a reservation.

#### Scenario: Page size is usable
- **WHEN** the page size is queried
- **THEN** it is positive and a power of two

#### Scenario: Reserve and release a range
- **WHEN** a caller reserves a range, commits part of it, writes to the committed bytes, and releases the reservation
- **THEN** each operation succeeds and the reservation is no longer usable

### Requirement: Exactly one platform implementation is built
The build SHALL select exactly one platform implementation: Win32 on Windows and POSIX on Unix-like systems. Generic foundation code SHALL NOT include platform system headers or contain platform preprocessor branches.

#### Scenario: Windows build
- **WHEN** the project is configured on Windows
- **THEN** the Win32 memory implementation is compiled and linked into the foundation

#### Scenario: POSIX build
- **WHEN** the project is configured on a Unix-like system
- **THEN** the POSIX memory implementation is compiled and linked into the foundation

#### Scenario: Unsupported platform
- **WHEN** the project is configured on a platform with neither a Win32 nor POSIX implementation
- **THEN** configuration fails with a clear error

### Requirement: Allocation failures terminate
If reserving memory or committing a required range fails, the foundation SHALL report an out-of-memory condition and terminate the process rather than returning a partially usable arena.

#### Scenario: Reservation failure
- **WHEN** the operating system cannot reserve the requested address range
- **THEN** the process reports an out-of-memory condition and terminates

#### Scenario: Commit failure
- **WHEN** the operating system cannot commit a required range during arena growth
- **THEN** the process reports an out-of-memory condition and terminates
