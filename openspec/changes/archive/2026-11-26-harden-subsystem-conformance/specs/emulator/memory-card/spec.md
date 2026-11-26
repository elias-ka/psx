# Spec Delta

## ADDED Requirements

### Requirement: The card is backed by a host image

When the machine is given a 128 KiB card image path for a port, it SHALL load
that image instead of formatting, SHALL update the image as sectors are written,
and SHALL write the image back before shutdown. Without an image path the card
SHALL be formatted in memory and SHALL persist across a machine reset.

#### Scenario: Existing image loads

- **WHEN** a machine is created with a path to a 128 KiB card image
- **THEN** the card exposes that image's directory and sectors instead of a fresh format

#### Scenario: Writes reach the image

- **WHEN** software writes a sector and the emulator shuts down
- **THEN** the image file contains the written sector

#### Scenario: No image path formats in memory

- **WHEN** no card image path is configured
- **THEN** the card is formatted and the BIOS reports 15 free blocks

#### Scenario: Image survives reset

- **WHEN** a card loaded from an image is reset
- **THEN** its contents are unchanged and no reformat occurs
