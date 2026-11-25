# Spec Delta

## RENAMED Requirements

- FROM: `### Requirement: GetID reports a licensed disc for the image region`
- TO: `### Requirement: GetID reports a licensed disc for the console region`

## MODIFIED Requirements

### Requirement: GetID reports a licensed disc for the console region

`GetID` SHALL acknowledge and then complete with a status byte, flags, disc type
`20h`, an ATIP byte, and the four-byte SCEx string matching the console region:
`SCEA` for America, `SCEE` for Europe, and `SCEI` for Japan. The console region
SHALL win when it differs from the mounted disc's license area.

#### Scenario: American image

- **WHEN** `GetID` runs on a machine whose region is America
- **THEN** the completion response ends with `53h 43h 45h 41h` (`SCEA`)

#### Scenario: European image

- **WHEN** `GetID` runs on a machine whose region is Europe
- **THEN** the completion response ends with `53h 43h 45h 45h` (`SCEE`)

#### Scenario: Japanese image

- **WHEN** `GetID` runs on a machine whose region is Japan
- **THEN** the completion response ends with `53h 43h 45h 49h` (`SCEI`)

#### Scenario: Console and disc regions differ

- **WHEN** `GetID` runs on an American machine with a European disc mounted
- **THEN** the completion response reports `SCEA`

### Requirement: Test commands report controller identity

Test subfunction `20h` SHALL return the controller date and version bytes,
`21h` SHALL return the door and head switches, and `22h` SHALL return the
console region string: `for U/C` for America, `for Europe` for Europe, and
`for Japan` for Japan. An unknown subfunction SHALL return the
invalid-subfunction error.

#### Scenario: Version

- **WHEN** software sends `Test 20h`
- **THEN** the acknowledge contains four bytes: year, month, day, and version

#### Scenario: Region string

- **WHEN** software sends `Test 22h` on a machine whose region is America
- **THEN** the acknowledge contains `for U/C`

#### Scenario: European region string

- **WHEN** software sends `Test 22h` on a machine whose region is Europe
- **THEN** the acknowledge contains `for Europe`

#### Scenario: Japanese region string

- **WHEN** software sends `Test 22h` on a machine whose region is Japan
- **THEN** the acknowledge contains `for Japan`

#### Scenario: Unknown subfunction

- **WHEN** software sends a Test subfunction the controller does not implement
- **THEN** the controller posts the error cause with error byte `10h`
