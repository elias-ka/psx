# Spec Delta

## REMOVED Requirements

### Requirement: Write queue preserves ordering
**Reason**: The bus no longer implements a deferred write queue. Every store commits to its backing memory when the CPU executes it, so there is nothing to flush and no bus-level ordering to preserve.

**Migration**: No software change is required. The previous implementation flushed the queue before every read and before every KSEG1 or device access, so callers could not observe the queue. The documented 4-word CPU write queue will be modelled again when DMA makes deferred stores observable.

## ADDED Requirements

### Requirement: Stores commit immediately
The bus SHALL apply every RAM and scratchpad store to its backing memory before the store completes, so any later read or device access observes the stored value. Cached and uncached stores SHALL behave identically in this respect.

#### Scenario: Read after store through another alias
- **WHEN** a store writes a value through KSEG1 and a read follows through KSEG0 to the same physical address
- **THEN** the read observes the stored value

#### Scenario: Store followed by device access
- **WHEN** a cached store to RAM is followed by an access to an I/O register
- **THEN** the I/O access is performed after the RAM store is visible

#### Scenario: Store followed by scratchpad read
- **WHEN** a store to the scratchpad is followed by a read of the same scratchpad address
- **THEN** the read observes the stored value
