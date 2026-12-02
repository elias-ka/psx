# Spec Delta

## MODIFIED Requirements

### Requirement: Texture sampling reads one texel

The GPU SHALL derive each textured pixel from the single texel selected by the
interpolated texture coordinate, after the texture window is applied. Filtering
SHALL NOT be part of the emulated sample.

#### Scenario: Default sampling is nearest

- **WHEN** a textured primitive is drawn
- **THEN** each pixel takes the colour of exactly one texel, and neighbouring texels contribute nothing

#### Scenario: A cut-out edge stays crisp

- **WHEN** a textured primitive's texel is transparent next to an opaque one
- **THEN** the transparent pixel is left unwritten, with no colour bled in from the opaque neighbour

#### Scenario: Filtering is opt-in

- **WHEN** the host presents the picture with a smoothing filter
- **THEN** the emulated frame buffer is unchanged and only the presented picture differs

## REMOVED Requirements

### Requirement: Texture filtering is selectable

**Reason**: Filtering was a presentation feature implemented inside the software rasterizer; it cost four dependent texel samples per pixel, changed the emulated frame buffer, and belongs to the host output path rather than the emulated GPU.

**Migration**: The emulated GPU always samples one texel; smoothed output is provided by the host output scaling filter added with the GPU renderer, and no emulated frame-buffer content depends on a filter setting.

### Requirement: Filter selection is a presentation choice

**Reason**: There is no in-VRAM filter mode left to keep out of emulated state or to survive a GPU reset.

**Migration**: Remove the `[video] bilinear` setting and the Bilinear filtering toggle; configure output filtering through the presentation scaler instead.
