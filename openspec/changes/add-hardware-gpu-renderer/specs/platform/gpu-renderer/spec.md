# Spec Delta

## Purpose

Defines how the windowed host selects and runs a GPU-backed rasterizer, how it
falls back to software rendering, and which presentation-only quality options
(MSAA and output scaling filters) it exposes.

## ADDED Requirements

### Requirement: The renderer backend is selectable

The host SHALL support `software`, `gpu`, and `auto` renderer choices through a
command-line option and a persisted video setting. `auto` SHALL use the GPU
backend when a usable SDL_GPU device is available and the software backend
otherwise. Headless runs SHALL default to software.

#### Scenario: Auto selects the GPU when available

- **WHEN** the windowed application starts with the `auto` renderer and a usable GPU device
- **THEN** the machine runs with the GPU renderer and the software renderer remains available for fallback

#### Scenario: Auto selects software without a GPU device

- **WHEN** the windowed application starts with the `auto` renderer and no usable GPU device
- **THEN** the machine runs with the software renderer and the reason is logged

#### Scenario: An explicit choice is honored

- **WHEN** the user selects the `software` or `gpu` renderer
- **THEN** the next boot uses that backend, and an explicit GPU choice falls back to software with a reported reason if the device cannot be created

#### Scenario: Headless runs stay software

- **WHEN** the emulator runs without a window
- **THEN** it uses the software renderer and does not create a GPU device

### Requirement: GPU backend failures fall back to software

If GPU device creation, pipeline creation, or shader loading fails, the
application SHALL report the failure and continue with the software renderer
instead of leaving the window without a picture.

#### Scenario: Device creation fails

- **WHEN** the GPU device cannot be created
- **THEN** the application logs the reason, selects the software renderer, and boots the game

#### Scenario: Shader loading fails

- **WHEN** a required shader or pipeline cannot be created
- **THEN** the application releases the partial GPU state and continues with the software renderer

### Requirement: MSAA levels are selectable

The GPU renderer SHALL support 2x, 4x, and 8x multisampling and an off setting.
The default SHALL be off. 16x SHALL NOT be offered. MSAA SHALL apply to the GPU
render target and its resolved VRAM.

#### Scenario: MSAA is off by default

- **WHEN** the application runs with default settings
- **THEN** the GPU render target is single-sampled and golden-image output is unaffected

#### Scenario: Supported levels are offered

- **WHEN** the user opens the video settings
- **THEN** the anti-aliasing choices are Off, 2x, 4x, and 8x, and no 16x choice is shown

#### Scenario: A level is applied live

- **WHEN** the user changes the anti-aliasing level while a game runs
- **THEN** the next presented field uses the new sample count without restarting the machine

### Requirement: Output scaling filters are selectable

The GPU presentation pass SHALL support nearest, bilinear, bicubic, and xBR
scaling. Nearest SHALL be the default. xBR SHALL be available at 2x and 4x.
Filters SHALL operate on the presented picture and SHALL NOT modify emulated
VRAM.

#### Scenario: Nearest preserves the pixel grid

- **WHEN** the nearest scaler is selected
- **THEN** each source pixel is replicated without blending with its neighbours

#### Scenario: Bilinear smooths the presented picture

- **WHEN** the bilinear scaler is selected
- **THEN** the picture is filtered between source pixels and the emulated VRAM is unchanged

#### Scenario: Bicubic uses a wider kernel

- **WHEN** the bicubic scaler is selected
- **THEN** the picture is filtered with a four-by-four source neighbourhood and the emulated VRAM is unchanged

#### Scenario: xBR uses an integer factor

- **WHEN** xBR is selected at 2x or 4x
- **THEN** the picture is edge-directed upscaled by that factor before the final fit, and the emulated VRAM is unchanged

#### Scenario: Filter changes are immediate

- **WHEN** the user changes the output scaling filter while a game runs
- **THEN** the next presented field uses the new filter

### Requirement: The software renderer remains a complete fallback

The software renderer SHALL remain able to run every supported machine state
without a GPU device, including headless runs, golden-image runs, and traced
runs.

#### Scenario: Headless golden run

- **WHEN** the GPU test harness runs without a GPU device
- **THEN** the software renderer produces the reference images

#### Scenario: Tracing stays on software

- **WHEN** GPU command tracing is enabled
- **THEN** the software renderer handles the frame so pixel tags remain exact
