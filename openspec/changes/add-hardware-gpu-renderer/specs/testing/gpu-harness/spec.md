# Spec Delta

## ADDED Requirements

### Requirement: The harness can run tests through the GPU renderer

The harness SHALL accept a renderer choice. With the GPU renderer selected, it
SHALL create an offscreen GPU device, run the same manifest through the
hardware backend, materialize the resulting VRAM, and compare it with the same
exact and coverage rules. The default SHALL remain the software renderer.

#### Scenario: GPU mode runs the default set

- **WHEN** the harness runs with the GPU renderer and a usable GPU device
- **THEN** it runs every selected manifest entry through the hardware backend and prints a summary

#### Scenario: GPU comparisons use the existing rules

- **WHEN** a GPU-mode test runs in exact or coverage mode
- **THEN** its materialized VRAM is compared with the same reference rules as the software mode

#### Scenario: GPU mode needs no window

- **WHEN** the harness runs with the GPU renderer in a headless environment
- **THEN** it uses an offscreen device and does not open a window

#### Scenario: No GPU device is available

- **WHEN** the harness explicitly requests the GPU renderer and no usable device exists
- **THEN** it reports the reason and exits with a failure status instead of silently running software

#### Scenario: Software remains the default

- **WHEN** the harness starts without a renderer option
- **THEN** it runs the software renderer and requires no GPU device
