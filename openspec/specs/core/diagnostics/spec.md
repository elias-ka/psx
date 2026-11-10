# core/diagnostics Specification

## Purpose

Provides consistent failure handling for invariant checks, so debug builds catch programmer errors early while release builds retain only the checks that must always hold.

## Requirements

### Requirement: CHECK is always enabled
`CHECK` SHALL evaluate its condition in every build. When the condition is false, it SHALL terminate the process after reporting the source file, line, and condition text.

#### Scenario: Passing check
- **WHEN** a `CHECK` condition is true
- **THEN** execution continues normally

#### Scenario: Failing check
- **WHEN** a `CHECK` condition is false
- **THEN** the process reports the file, line, and condition, then terminates

### Requirement: DCHECK is debug-only
`DCHECK` SHALL evaluate its condition in debug builds and SHALL be compiled out when `NDEBUG` is defined. A false debug-only check SHALL fail the same way as `CHECK`. Expressions passed to `DCHECK` SHALL NOT rely on side effects.

#### Scenario: Failing debug check
- **WHEN** a `DCHECK` condition is false in a build without `NDEBUG`
- **THEN** the process reports the file, line, and condition, then terminates

#### Scenario: Release build ignores debug checks
- **WHEN** a release build defines `NDEBUG`
- **THEN** `DCHECK` conditions are not evaluated and do not affect execution

### Requirement: NOTREACHED handles impossible paths
`NOTREACHED` SHALL terminate the process in every build after reporting the source location. It SHALL be used for paths that are logically impossible, not for ordinary error handling.

#### Scenario: Impossible path is reached
- **WHEN** control reaches a `NOTREACHED` marker
- **THEN** the process reports the location and terminates
