# Spec Delta

## ADDED Requirements

### Requirement: Adjacent polygons leave no interior seam

The GPU SHALL write the pixel column at a polygon edge that lands exactly on an
integer, so two primitives that share that edge leave no gap through which the
cleared frame buffer shows.

#### Scenario: Shared exact edge

- **WHEN** two polygons meet along an edge whose position lands exactly on an integer column for a scanline
- **THEN** that column is written by at least one of them and the cleared background does not show through

#### Scenario: Exact right edge of a single polygon

- **WHEN** a polygon's right-descending edge lands exactly on an integer column
- **THEN** the column is still written, even though the shipped reference capture leaves it unwritten

### Requirement: Polygon texture coordinates are sampled at the pixel position

The GPU SHALL evaluate a textured polygon's interpolated texture coordinates at
the pixel's integer position, matching the rectangle path, and SHALL truncate the
result to the texel containing that position before applying the texture window.

#### Scenario: Scaled texture mapping

- **WHEN** a textured polygon maps more texture rows or columns than screen pixels, or fewer
- **THEN** each pixel samples the texel selected by the hardware reference image for that polygon

#### Scenario: Unscaled texture mapping

- **WHEN** a textured polygon maps exactly one texel per pixel
- **THEN** consecutive pixels sample consecutive texels with no shift relative to the rectangle path

#### Scenario: Transparent texel at a scaled edge

- **WHEN** a texture boundary falls inside a scaled textured polygon
- **THEN** the boundary is placed at the same pixel row or column as the hardware reference image

### Requirement: Textured spans advance shading for every pixel

The GPU SHALL advance Gouraud shading and texture stepping once per pixel of a
span, including pixels whose sampled texel is zero and are therefore left
unwritten.

#### Scenario: Transparent texel inside a Gouraud span

- **WHEN** a Gouraud textured span covers a zero texel between two drawn texels
- **THEN** the pixels after the zero texel use the colours they would have had if the texel had been drawn

### Requirement: Texture coordinate stepping follows the interpolation plane

The GPU SHALL select each pixel's texel from the same linear interpolation of the
vertex texture coordinates, so the selected texel at any pixel of a span is the
one that pixel's interpolated coordinate names.

#### Scenario: Long span

- **WHEN** a textured span is hundreds of pixels wide
- **THEN** its last pixels still sample the texels named by their interpolated coordinates rather than a neighbouring texel

#### Scenario: Steep texture gradient

- **WHEN** a polygon compresses many texels into one pixel step
- **THEN** the texel pattern across the span matches the hardware reference image without progressive drift

## MODIFIED Requirements

### Requirement: Polygons render as filled spans

The GPU SHALL rasterize triangles and quads as filled areas, splitting each quad
into the triangles formed by vertices 1-2-3 and 2-3-4, and SHALL interpolate vertex
colors and texture coordinates linearly in screen space.

#### Scenario: Triangle fill rule
- **WHEN** a polygon covers a pixel center
- **THEN** that pixel is written, and a pixel beyond the polygon's span for that scanline is skipped, except that an edge landing exactly on an integer column still writes that column

#### Scenario: Quad diagonal
- **WHEN** a quad is drawn
- **THEN** the shared diagonal is filled exactly once and no gap appears between the two triangles

#### Scenario: Affine interpolation
- **WHEN** a Gouraud-shaded or textured polygon spans the screen
- **THEN** its colors and texture coordinates change linearly across each scanline

#### Scenario: Edge length rejection
- **WHEN** a polygon edge exceeds the documented 1023-pixel horizontal or 511-pixel vertical limit
- **THEN** the polygon is not drawn