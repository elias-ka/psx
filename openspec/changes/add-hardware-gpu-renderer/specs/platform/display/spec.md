# Spec Delta

## MODIFIED Requirements

### Requirement: The picture is presented at whole-number scale

The host SHALL place the emulated picture in the largest whole-number multiple
of its base image and SHALL fill unused window area with the letterbox colour.
With the nearest output scaler the base image SHALL be replicated by an integer
factor. With a smoothing scaler the base image SHALL be filtered only inside
that whole-number rectangle.

#### Scenario: A resize keeps whole pixels

- **WHEN** the window is resized to a size that is not an exact multiple of the base image
- **THEN** the picture is drawn at the largest whole multiple that fits and the remaining area is letterboxed

#### Scenario: An exact multiple leaves no bars

- **WHEN** the window is an exact multiple of the base image
- **THEN** the picture fills the window with no letterbox area

#### Scenario: A smoothing filter stays inside the rectangle

- **WHEN** the window is resized while bilinear, bicubic, or xBR scaling is selected
- **THEN** the picture is filtered inside the largest whole-number multiple of the base image and the remaining area is letterboxed
