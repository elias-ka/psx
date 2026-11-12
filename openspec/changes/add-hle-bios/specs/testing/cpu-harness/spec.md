# Spec Delta

## REMOVED Requirements

### Requirement: BIOS image is required
**Reason**: The HLE BIOS lets CPU tests run without a real BIOS image, which is
faster and removes the dependency on BIOS boot behavior.
**Migration**: Omit the BIOS path. If a BIOS is supplied, the harness continues
to validate and use it.

## ADDED Requirements

### Requirement: BIOS image is optional

The harness SHALL run CPU tests with the HLE BIOS when no BIOS image is
supplied, and SHALL validate and use a supplied image when one is present.

#### Scenario: No BIOS supplied
- **WHEN** the harness starts without a BIOS path
- **THEN** it runs the selected tests using the HLE BIOS

#### Scenario: Invalid BIOS supplied
- **WHEN** a supplied BIOS image has the wrong size or format
- **THEN** it reports an invalid-BIOS error and does not run tests

#### Scenario: Valid BIOS supplied
- **WHEN** a valid BIOS image is supplied
- **THEN** the harness uses it instead of the HLE BIOS
