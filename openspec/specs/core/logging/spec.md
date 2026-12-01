# core/logging Specification

## Purpose

Gives every part of the emulator one logging entry point with levels, source
locations, and swappable output sinks, so diagnostics can be filtered and sent
to a terminal or a file without changing the call sites.

## Requirements

### Requirement: Every target logs through one namespace

The core library SHALL provide a logging namespace that the core, the host
layer, the frontends, the tests, and the tools can all call without adding a
dependency of their own.

#### Scenario: A core translation unit logs

- **WHEN** a file compiled into the core library writes a log record
- **THEN** the record reaches the configured sinks

#### Scenario: A frontend logs

- **WHEN** the windowed application or the command-line emulator logs
- **THEN** it uses the same entry point as the core and shares its configuration

### Requirement: Records are filtered by level

Logging SHALL support the levels trace, debug, info, warning, error, critical,
and off, in that order, and SHALL drop a record below the configured level
without formatting it.

#### Scenario: A low level is filtered

- **WHEN** the level is info and a debug record is written
- **THEN** nothing is emitted and the arguments are not formatted

#### Scenario: Off silences everything

- **WHEN** the level is off
- **THEN** no record is emitted at any level

#### Scenario: A high level passes

- **WHEN** the level is warning and an error record is written
- **THEN** the record is emitted

### Requirement: Every record names its subsystem

The logging namespace SHALL define a channel for each emulated subsystem — at
least core, cpu, bus, dma, gpu, spu, cdrom, disc, mdec, gte, sio0, sio1, pad,
card, timers, interrupts, machine, jit, host, and shell — and every record
SHALL carry exactly one channel.

#### Scenario: Records carry their channel

- **WHEN** the GPU writes a record
- **THEN** the emitted record identifies the GPU channel

#### Scenario: Every subsystem has a channel

- **WHEN** the channel list is inspected
- **THEN** each emulated subsystem the project ships has its own entry

### Requirement: Levels can be set per channel

Logging SHALL apply a global level to every channel and SHALL allow a single
channel to override it, including turning one channel off while the rest keep
logging.

#### Scenario: One channel is raised

- **WHEN** the global level is warning and the CD-ROM channel is set to trace
- **THEN** CD-ROM trace records are emitted and other channels stay at warning

#### Scenario: One channel is silenced

- **WHEN** the GPU channel is set to off
- **THEN** no GPU record is emitted whatever the global level is

### Requirement: Every record reports its source location

Each emitted record SHALL include the source file and line of the call site.

#### Scenario: File and line appear

- **WHEN** a record is written from a known line of a known file
- **THEN** the record carries that file name and line number

### Requirement: The console sink colours records by level

The console sink SHALL write to standard output for levels up to warning and to
standard error above it, SHALL colour each level when the destination accepts
colour, and SHALL write plain text when it does not.

#### Scenario: A terminal gets colour

- **WHEN** the console is a terminal that supports colour
- **THEN** each level is written with its own colour

#### Scenario: A redirected stream gets plain text

- **WHEN** the output is redirected to a file or a pipe
- **THEN** the record is written without colour escape sequences

### Requirement: The file sink writes to a chosen file

A file sink SHALL append the same records as the console sink to a caller-chosen
path, without colour, and SHALL report a path it cannot open.

#### Scenario: Records reach the file

- **WHEN** a file sink is installed for a path and a record is written
- **THEN** the file receives that record with its level and source location

#### Scenario: An unusable path is reported

- **WHEN** the file sink cannot open its path
- **THEN** the failure is reported and logging continues to the other sinks

### Requirement: The file sink can cap its size

A file sink SHALL take a maximum size in bytes, where zero means unlimited, and
SHALL keep the file under that cap by emptying it and continuing with the newest
records.

#### Scenario: Zero means unlimited

- **WHEN** the sink is created with a maximum of zero
- **THEN** it keeps appending and never empties the file on its own

#### Scenario: Reaching the cap keeps the newest records

- **WHEN** appending a record would take the file past its maximum
- **THEN** the file is emptied first and the record is written after it

#### Scenario: A record larger than the cap

- **WHEN** a single record is longer than the maximum
- **THEN** the file is emptied and holds only that record

### Requirement: Logging works without exceptions or RTTI

The logging layer SHALL build and run in every target under the project's
disabled-exception and disabled-RTTI settings.

#### Scenario: A build with exceptions disabled

- **WHEN** the project is built with exceptions and RTTI disabled
- **THEN** the logging library and its callers compile and link, and a failed
  record does not unwind

### Requirement: Concurrent writers do not interleave

Records written from the emulation worker and from the main thread SHALL reach
the sinks as whole lines.

#### Scenario: Worker and main thread log at once

- **WHEN** both threads write records concurrently
- **THEN** every emitted line contains exactly one record
