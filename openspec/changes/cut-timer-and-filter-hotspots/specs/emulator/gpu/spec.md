## ADDED Requirements

### Requirement: Texture sampling reads one texel

The GPU SHALL derive each textured pixel from the single texel selected by the
interpolated texture coordinate, after the texture window is applied. Filtering
SHALL NOT be part of the emulated sample: a host MAY offer a smoothed picture as
an opt-in presentation choice, but that choice SHALL default to off and SHALL
NOT change the emulated frame buffer.

#### Scenario: Default sampling is nearest
- **WHEN** a textured primitive is drawn with no host filter option selected
- **THEN** each pixel takes the colour of exactly one texel, and neighbouring texels contribute nothing

#### Scenario: A cut-out edge stays crisp
- **WHEN** a textured primitive's texel is transparent next to an opaque one
- **THEN** the transparent pixel is left unwritten, with no colour bled in from the opaque neighbour

#### Scenario: Filtering is opt-in
- **WHEN** the host selects the smoothed presentation mode
- **THEN** the emulated frame buffer produced by the GPU is unchanged and only the presented picture differs
