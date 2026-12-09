# Spec Delta

## ADDED Requirements

### Requirement: Publishing is gated on warnings-as-errors and schema freshness

The release workflow SHALL configure with warnings-as-errors enabled and
SHALL run the full `ctest -R psx` suite (which includes the debug-state
schema freshness check) on both platforms before any archive is published.
A warning-as-error compile failure or a stale generated schema SHALL fail
the run and leave no new release, exactly as a failing test does.

#### Scenario: A stale schema blocks the release

- **WHEN** a tag is pushed with a `debug_state_schema.inc` that differs from the generator output
- **THEN** the workflow fails at the test step and no GitHub Release is created for that tag

#### Scenario: A clean tree publishes as before

- **WHEN** a tag is pushed with no warnings under the enabled warning set and a fresh generated schema
- **THEN** both platform archives build, tests pass, and the release is published with checksums as before
