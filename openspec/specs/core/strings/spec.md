# core/strings Specification

## Purpose

Provides non-owning byte string views plus arena-backed helpers for comparing, searching, slicing, and materializing strings, keeping text handling allocation-free unless ownership is explicitly requested.

## Requirements

### Requirement: Strings are non-owning views
A string view SHALL consist of a byte pointer and a length. It SHALL NOT own storage, SHALL NOT allocate when constructed, and SHALL NOT require null termination. A view constructed from a string literal SHALL exclude the terminating null byte.

#### Scenario: Literal length excludes terminator
- **WHEN** a view is constructed from the literal `"hello"`
- **THEN** its length is five and its bytes compare equal to the literal text

#### Scenario: Default view is empty
- **WHEN** a view is default-constructed
- **THEN** it has zero length and is safe to compare and search

### Requirement: Equality and ordering are byte-wise
String views SHALL compare equal when their lengths match and all bytes match. Ordering SHALL be lexicographic by unsigned byte value, with a shorter prefix ordering before a longer string. Case-folded equality SHALL compare ASCII letters without regard to case.

#### Scenario: Equal views
- **WHEN** two views contain the same bytes and length
- **THEN** equality is true

#### Scenario: Different lengths
- **WHEN** one view is a prefix of another
- **THEN** the shorter view orders before the longer one

#### Scenario: Case-folded equality
- **WHEN** two views differ only in ASCII letter case
- **THEN** case-folded equality is true while byte equality is false

### Requirement: Views support slicing and searching
The string API SHALL support taking or removing bytes from the head or tail, finding a byte sequence, splitting at a delimiter, trimming ASCII whitespace, and testing prefixes and suffixes.

#### Scenario: Find a substring
- **WHEN** a view contains a requested byte sequence
- **THEN** search returns the index of its first occurrence, or a negative result when absent

#### Scenario: Split at a delimiter
- **WHEN** a view contains a delimiter
- **THEN** splitting returns the bytes before it and the bytes after it, and reports that the delimiter was present

#### Scenario: Trim whitespace
- **WHEN** a view has leading and trailing ASCII whitespace
- **THEN** trimming returns the view without that whitespace

### Requirement: Materialization uses an arena
Operations that produce owned strings SHALL allocate their storage from a caller-provided arena. Cloning SHALL copy the view bytes, concatenation and path joining SHALL produce a new arena-backed view, and conversion to a C string SHALL append a terminating null byte.

#### Scenario: Clone copies bytes
- **WHEN** a view is cloned into an arena
- **THEN** the result compares equal to the original and does not alias the original storage

#### Scenario: Join a directory and name
- **WHEN** a non-empty directory other than `"."` is joined with a name
- **THEN** the result contains the directory, a slash, and the name

#### Scenario: Convert to C string
- **WHEN** a view is converted into an arena-backed C string
- **THEN** the result contains the view bytes followed by a null byte

### Requirement: Hashing is stable for equal bytes
The string API SHALL provide a deterministic hash over the view bytes. Two equal views SHALL produce the same hash.

#### Scenario: Equal views hash equally
- **WHEN** two views contain identical bytes and length
- **THEN** their hashes are identical
