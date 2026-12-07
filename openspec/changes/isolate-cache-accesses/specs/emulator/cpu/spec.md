# Spec Delta

## MODIFIED Requirements

### Requirement: Cache isolation suppresses stores

When cache isolation is enabled, loads and stores SHALL NOT modify main memory
or the scratchpad and SHALL NOT raise a bus error.

#### Scenario: Store while isolated

- **WHEN** the CPU executes a store while cache isolation is enabled
- **THEN** main memory and the scratchpad are not modified

#### Scenario: Isolated load does not touch memory or fault

- **WHEN** the CPU executes an isolated load from the scratchpad, an I/O
  address, or an unmapped address
- **THEN** the scratchpad and bus are not read and no bus-error exception is
  taken

#### Scenario: Isolation disabled

- **WHEN** cache isolation is disabled and the CPU executes a store
- **THEN** the store reaches the bus and updates its target

## ADDED Requirements

### Requirement: Isolated accesses use the BCC-selected cache storage

With cache isolation enabled, loads and stores SHALL access the i-cache storage
selected by BCC. Address bits 11-2 select the code word and bits 11-4 the tag
line. With `IS1` clear, stores write nothing and loads return the code word left
by an earlier isolated store. With `IS1` set, `TAG` selects tag storage,
otherwise code-word storage. Isolated loads apply the normal width extraction
and sign extension.

#### Scenario: Code-word readback

- **WHEN** an isolated store leaves a value in code-word storage and a later
  isolated load reads the same index with `IS1` set and `TAG` clear
- **THEN** the load returns that value, extracted and sign-extended for its
  width

#### Scenario: IS1 clear

- **WHEN** `IS1` is clear and the CPU executes an isolated store
- **THEN** the store does not change code-word or tag storage

#### Scenario: Halfword and byte stores write the whole register

- **WHEN** an isolated halfword or byte store executes
- **THEN** the whole register value is written to the selected cache storage

### Requirement: Isolated tag reads expose valid and match bits

An isolated tag read SHALL return the per-word valid bits in bits 3-0 and SHALL
set bit 4 when the stored address field matches the read address.

#### Scenario: Tag mode readback

- **WHEN** an isolated store writes tag memory and a later isolated load reads
  the same line in tag mode
- **THEN** the load returns the valid bits in bits 3-0 and sets bit 4 when the
  stored address field matches the load address
