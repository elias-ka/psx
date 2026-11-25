# Conformance: CD-ROM commands

Audited against `ps1_docs/cdr/cdromdrive.md` (Command Summary and Test
subfunctions) after the command table and queue changes. "ACK" and "COMPLETE"
are the `HINTSTS` cause bytes (3 and 2). Status bytes are the drive status at
that point.

| Cmd | Command | Params | ACK | COMPLETE | Conformance |
| --- | --- | --- | --- | --- | --- |
| 01h | Nop | none | status | - | matches |
| 02h | Setloc | min, sec, frame | status | - | matches; invalid MSF returns error `10h` |
| 03h | Play | track (optional) | status + playing | - | matches; data track returns error `10h` |
| 06h | ReadN | none | status + seeking | implicit seek, no completion | matches |
| 07h | Standby/MotorOn | none | status | status | matches; motor already on returns error `20h` |
| 08h | Stop | none | status before | status after, motor clear | matches |
| 09h | Pause | none | status before | status after | matches; seek in progress returns error `80h` |
| 0Ah | Init | none | status before | status after, mode `20h`, motor on | matches; second Init dropped while completion queued |
| 0Bh | Mute | none | status | - | matches |
| 0Ch | Demute | none | status | - | matches |
| 0Dh | Setfilter | file, channel | status | - | matches |
| 0Eh | Setmode | mode | status | - | matches |
| 0Fh | Getparam | none | status, mode, `00h`, file, channel | - | matches |
| 10h | GetlocL | none | header + subheader (8 bytes) | - | matches; requires a valid position, not a spun-up check |
| 11h | GetlocP | none | track, index, rel MSF, abs MSF | - | matches; same spun-up note |
| 13h | GetTN | none | status, first, last (BCD) | - | matches; no tracks returns error `10h` |
| 14h | GetTD | track | status, min, sec (BCD) | - | matches; track 0 reports lead-out, frame dropped |
| 15h | SeekL | none | status + seeking | status, seeking clear | matches; target at/beyond lead-out returns seek error `04h` |
| 16h | SeekP | none | status + seeking | status, seeking clear | matches |
| 19h | Test 20h | sub | year, month, day, version | - | matches (`95h 07h 24h C1h`) |
| 19h | Test 21h | sub | POS0/door byte | - | matches; door stays closed |
| 19h | Test 22h | sub | `for U/C`, `for Europe`, `for Japan` | - | matches |
| 19h | Test other | sub | - | - | error `10h`, per the reference table |
| 1Ah | GetID | none | status | status, flags, `20h`, ATIP, `SCEx` | matches; console region wins |
| 1Bh | ReadS | none | status + seeking | implicit seek | matches |
| 1Ch | Reset | none | status | - | matches; drive state cleared, disc kept |
| 1Eh | ReadTOC | none | status | status | matches; reported version is `C1h`, so no version gate needed |

## Deviations

- **Init/Stop acknowledge status (fixed)**: both used the post-transition
  status for the acknowledge. The spec requires the status before and after, so
  Init and Stop now capture the acknowledge status before changing state.
- **Spun-down check**: `GetlocL` and `GetlocP` validate `position_valid` and the
  sector type, but do not reject a stopped motor explicitly. The reference
  notes "error if disc is spun down"; the spec does not require it, and a
  stopped motor leaves no valid position in practice.
- **Not implemented, outside the spec**: `Forward`/`Backward` (`04h`/`05h`),
  `Setsession` (`12h`), `SetClock`/`GetClock` (`17h`/`18h`), `GetQ` (`1Dh`),
  `VideoCD` (`1Fh`), and the hardware-only Test subfunctions. They fall through
  to the unsupported-command error `40h`, which matches how the other unused
  opcodes are reported.
- **MotorOn name**: the reference table calls `07h` "Standby"; the spec and the
  implementation treat it as a motor-on command with the documented `20h`
  rejection when the motor is already running.
