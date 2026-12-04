# Spec Delta

## ADDED Requirements

### Requirement: Plain textured spans render identically through the specialized path

A textured span with no semi-transparency, dithering, mask check, mask set,
tracing, or raw modulation SHALL render the same pixels through the specialized
plain writer as through the generic span writer. The specialization SHALL be
bounded to the plain and generic forms on top of the existing bilinear and
texture-depth classes. `ps1_docs/gpu/render-polygon-commands.md`

#### Scenario: Plain 4-bit and 8-bit textures

- **WHEN** a textured polygon with a 4-bit or 8-bit page, Gouraud shading, and no optional span effects is drawn
- **THEN** every written pixel matches the GPU reference image and the generic writer

#### Scenario: Plain 16-bit texture

- **WHEN** a 16-bit textured polygon with no optional span effects is drawn
- **THEN** every written pixel matches the GPU reference image

#### Scenario: Effectful span keeps the generic path

- **WHEN** a textured span enables semi-transparency, dithering, mask check, mask set, tracing, or raw modulation
- **THEN** it uses the generic writer and still matches the corresponding reference image
