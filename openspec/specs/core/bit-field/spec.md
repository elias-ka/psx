# core/bit-field Specification

## Purpose

Provides a portable bitfield view over a storage word: named subfields are extracted and inserted by bit position from the least-significant bit, with identical behavior on every supported host compiler and byte order.

## Requirements

### Requirement: Portable field extraction and insertion
A bitfield field SHALL extract and insert its value by bit position counted from the least-significant bit of the storage word, independently of host byte order and compiler bitfield allocation rules.

#### Scenario: Extract a middle field
- **WHEN** a 5-bit field at position 7 is read from storage word `0x3C0`
- **THEN** the value is 7

#### Scenario: Insert into a middle field
- **WHEN** a 5-bit field at position 7 is assigned 7 in storage word `0`
- **THEN** the storage word is `0x380`

### Requirement: Field isolation
Writing one field SHALL NOT alter any bits outside that field, and assigning a value wider than the field SHALL keep only the field's low bits.

#### Scenario: Neighbouring fields are preserved
- **WHEN** a field at position 8 is assigned while storage word `0x00FF` is held in a struct with a field at position 0
- **THEN** bits 0–7 still read back as `0xFF`

#### Scenario: Overwide assignment truncates
- **WHEN** 255 is assigned to a 4-bit field
- **THEN** reading the field returns 15

### Requirement: Signed fields sign-extend
A field whose value type is signed SHALL sign-extend on extraction from the field's most-significant bit, and SHALL mask on insertion.

#### Scenario: Negative subfield value
- **WHEN** a 5-bit signed field at position 0 is read from storage word `0b11101`
- **THEN** the value is -3

#### Scenario: Assigning a negative value
- **WHEN** -1 is assigned to a 5-bit signed field at position 4 in storage word `0`
- **THEN** the storage word is `0x1F0` and the field reads back -1

### Requirement: Enum-backed fields
A field whose value type is an enumeration SHALL store the enumeration's underlying value in a separate storage type and convert to and from the enumeration type.

#### Scenario: Enum field round-trip
- **WHEN** an enum value is assigned to a 7-bit enum-backed field and read back
- **THEN** the result equals the assigned enumeration value

### Requirement: Copy assignment is deleted
Bitfield fields SHALL NOT support copy assignment, so assigning one field to another field of the same type is rejected at compile time instead of copying the whole storage word.

#### Scenario: Field-to-field assignment rejected
- **WHEN** code attempts to copy-assign a bitfield field from another field of the same instantiation
- **THEN** compilation fails, and the existing type-trait checks in the foundation tests confirm the assignment is not viable

### Requirement: Invalid field parameters are rejected at compile time
Field declarations whose position and bit count exceed the storage width, or whose bit count is zero or wider than the value type, SHALL be rejected at compile time.

#### Scenario: Out-of-range declaration rejected
- **WHEN** a field is declared with position plus bit count exceeding the storage width
- **THEN** compilation fails with a static assertion diagnostic
