# Spec Delta

## Purpose

Provides a built-in BIOS replacement so PS-EXEs boot without a BIOS image, with
high-level services for heap, TTY, cache, events, and program exit instead of
emulating BIOS internals.

## ADDED Requirements

### Requirement: PS-EXE boots without a BIOS image

The machine SHALL boot a PS-EXE directly when no BIOS image is supplied, starting
at the PS-EXE entry point and resolving BIOS calls through the HLE layer.

#### Scenario: No BIOS image
- **WHEN** the emulator is given a PS-EXE and no BIOS image
- **THEN** execution begins at the PS-EXE entry point without fetching BIOS code

#### Scenario: Invalid PS-EXE
- **WHEN** the supplied file does not contain a valid PS-EXE header
- **THEN** the run is rejected with an error and no guest code executes

### Requirement: BIOS vectors dispatch to high-level services

Calls to the A0, B0, and C0 vectors SHALL be served by the HLE layer and return
to the caller with the result the called service defines.

#### Scenario: Known call returns to the caller
- **WHEN** guest code calls a vector with a supported function id
- **THEN** the HLE layer performs the service and resumes at the caller's return address

#### Scenario: No fallthrough into zeroed memory
- **WHEN** guest code calls a vector
- **THEN** execution never continues into the zero-filled vector bytes

### Requirement: Heap calls use guest memory

Heap services SHALL allocate from the guest heap established by `InitHeap` and
SHALL NOT allocate from the host heap.

#### Scenario: Allocation after InitHeap
- **WHEN** the guest initializes a heap and then allocates
- **THEN** the returned pointer lies inside that heap and is suitably aligned

#### Scenario: Allocation before InitHeap
- **WHEN** the guest allocates before initializing a heap
- **THEN** the allocation fails and returns zero rather than using host memory

### Requirement: TTY output is captured

The HLE layer SHALL route character and formatted output to the shared TTY buffer
so tests and frontends can observe it.

#### Scenario: Character output
- **WHEN** the guest writes a character through a BIOS output call
- **THEN** that character appears in the TTY buffer in order

#### Scenario: Formatted output
- **WHEN** the guest calls formatted output
- **THEN** the expanded text appears in the TTY buffer

### Requirement: VBlank events complete waits

The HLE layer SHALL signal its VBlank-related event once per emulated field so
guest wait loops that depend on it make progress.

#### Scenario: Wait for VBlank
- **WHEN** the guest waits on the VBlank event
- **THEN** the wait completes after the next emulated field

### Requirement: Unimplemented calls halt deterministically

An unsupported BIOS function SHALL be reported with its vector, function id, and
arguments, and the run SHALL stop instead of continuing with undefined state.

#### Scenario: Unsupported function
- **WHEN** the guest calls an unsupported BIOS function
- **THEN** the diagnostic is reported and the machine stops

### Requirement: Exit terminates the run

Program-exit services SHALL mark the run as finished so the host loop stops
normally.

#### Scenario: Guest exits
- **WHEN** the guest calls a BIOS exit service
- **THEN** the host run loop stops and reports a normal exit
