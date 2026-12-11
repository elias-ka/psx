# testing/gpu-harness Specification

## Purpose

Runs prebuilt, bare-metal GPU test PS-EXE programs against SlopStation, derives the image
that would appear on the emulated display, and reports pass or fail by comparing it
with the test's reference PNG in exact-color or coverage mode.

## Requirements

### Requirement: Harness runs GPU tests from a manifest

The harness SHALL select GPU tests from a manifest that names each test, its PS-EXE
path, its reference image path, and an optional comparison mode, relative to the
manifest location.

#### Scenario: Run the default set
- **WHEN** the harness starts without test-name arguments
- **THEN** it runs every entry in the default GPU manifest

#### Scenario: Select named tests
- **WHEN** the harness is given one or more test names
- **THEN** it runs only the matching manifest entries

#### Scenario: Missing asset
- **WHEN** an entry's PS-EXE or reference image is missing
- **THEN** the harness reports that test as failed with the missing path and continues

### Requirement: Each test runs for a bounded budget

The harness SHALL load and execute each test without requiring a BIOS image and SHALL
stop that test at a configurable instruction budget.

#### Scenario: Run to budget
- **WHEN** a test has not halted by the end of its instruction budget
- **THEN** the harness stops it, compares the current display image, and reports the result

#### Scenario: Deterministic rerun
- **WHEN** the same test runs twice with the same budget
- **THEN** the derived display image is identical between runs

### Requirement: The display image is derived from VRAM

The harness SHALL derive the displayed image from the GPU's 1024x512 15-bit VRAM
using the reference image's dimensions and the active display setup.

#### Scenario: Display origin
- **WHEN** the active display starts at a non-zero VRAM position
- **THEN** the derived image begins at that position

#### Scenario: Diagnostic image
- **WHEN** a test fails comparison
- **THEN** the harness can write the derived image as a PNG for inspection

### Requirement: Exact comparison uses raw framebuffer values

In exact mode the harness SHALL compare 5-bit channel values rather than raw 8-bit
PNG values, and SHALL report a pass only when every pixel matches.

#### Scenario: Exact match
- **WHEN** every derived pixel equals the corresponding reference pixel after reduction to 5 bits
- **THEN** the harness reports the test as passed

#### Scenario: Exact mismatch
- **WHEN** any derived pixel differs from the reference
- **THEN** the harness reports the test as failed and reports how many pixels differ

### Requirement: Coverage comparison tolerates display transforms

In coverage mode the harness SHALL compare whether each pixel was drawn rather than
its exact color, tolerating differences confined to silhouette boundaries and up to
0.1% of compared pixels as dark-end quantization noise, so references captured
through a gamma or display transform still validate geometry, clipping, and
transparency.

#### Scenario: Identical silhouette
- **WHEN** the set of drawn pixels matches the reference
- **THEN** the harness reports the test as passed even if color values differ

#### Scenario: One-pixel boundary shift
- **WHEN** a differing pixel is on the silhouette boundary in both images
- **THEN** the harness tolerates it and reports how many edge pixels were tolerated

#### Scenario: Interior coverage mismatch beyond the noise budget
- **WHEN** interior differences exceed 0.1% of the compared pixels
- **THEN** the harness reports the test as failed and reports how many pixels differ

### Requirement: Aggregate exit status

The harness SHALL exit successfully only when every selected test passes, and SHALL
print a summary naming the tests that ran, passed, and failed.

#### Scenario: All selected tests pass
- **WHEN** every selected test matches its reference under its configured mode
- **THEN** the harness exits successfully and prints a passing summary

#### Scenario: Any selected test fails
- **WHEN** at least one selected test mismatches or has a missing asset
- **THEN** the harness exits with a failure status and names the failing tests

### Requirement: Derived display image follows the active color depth

The harness SHALL derive each displayed pixel using the color depth selected by
the GPU's display mode, reading RGB555 for 15bpp and three VRAM bytes for
24bpp.

#### Scenario: 24bpp golden test
- **WHEN** a test selects a 24bpp display and supplies a reference image
- **THEN** the derived image uses the 24bpp byte stream and can match the reference exactly

#### Scenario: 15bpp golden tests are unchanged
- **WHEN** a test selects a 15bpp display
- **THEN** the derived image still uses RGB555 and existing golden results do not change
