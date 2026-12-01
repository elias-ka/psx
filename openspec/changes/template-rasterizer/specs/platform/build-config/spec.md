# Spec Delta

## ADDED Requirements

### Requirement: The benchmark measures rasterizer specialization against a paired baseline

The headless `--path raster` benchmark SHALL report textured 4-bit, 8-bit, and
16-bit Mpx/s, Gouraud Mpx/s, and solid-rectangle Mpx/s. Acceptance SHALL use at
least five alternating baseline and candidate runs on the same host and session
and compare medians.

#### Scenario: Textured 4-bit floor

- **WHEN** the paired raster measurement runs the 4-bit textured workload
- **THEN** the candidate median is at least 1.10 times the baseline median

#### Scenario: Textured 8-bit floor

- **WHEN** the paired raster measurement runs the 8-bit textured workload
- **THEN** the candidate median is at least 1.10 times the baseline median

#### Scenario: Textured 16-bit floor

- **WHEN** the paired raster measurement runs the 16-bit textured workload
- **THEN** the candidate median is at least 1.04 times the baseline median

#### Scenario: Other raster workloads do not regress

- **WHEN** the paired raster measurement runs the Gouraud and solid-rectangle workloads
- **THEN** each candidate median is at least 0.95 times its baseline median

#### Scenario: Measurement is reportable

- **WHEN** the raster benchmark finishes
- **THEN** it prints seconds, Mpx/s, and the workload name for every case
