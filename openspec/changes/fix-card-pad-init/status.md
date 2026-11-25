# Status: paused

Tasks 1.1-1.3 are complete. The card model is verified; the BIOS card driver
never starts a card poll.

## Evidence

- The loop at `0xBFC09144..0xBFC091B0` is called from `0xBFC08BAC`; the caller
  is a card directory/status routine.
- `InitCARD2` (`0x5DA8`), `StartCARD2` (`0x4C70`), and `_bu_init`
  (`0xBFC09914`) each run once.
- `0xBFC09144` runs 38 times and `0x5E80` runs 43 times; the status table at
  `0xA001B9D0..0xA001B9EF` stays zero.
- The SIO0 trace in the last 120 entries contains only pad address `01h`;
  address `81h` is never sent and the memory-card phase stays 0/idle.
- A controlled `81h` poll proves the card model works: STAT reads `0x0287`,
  the card phase is 1, `/ACK` is 1, the reply FLAG is `08h`, and IRQ7 is
  requested.
- Running with no card still spins the same status loop; a 500-cycle SIO0 delay
  also did not change it. Both experiments were reverted.

## Region hypothesis

Rayman is a PAL game. The traces above use `SCPH1001.BIN` (NTSC). The intended
PAL BIOS, `SCPH5502.BIN`, fails earlier with a Reserved Instruction at
`0x8005A2F4` and then hangs in A0(40h) `SystemErrorUnresolvedException`. The
card-init hang may be a consequence of the PAL/NTSC BIOS mismatch rather than a
card-model defect.

## Recommendation

Stop forcing the card-init path on the NTSC BIOS. Capture a separate
`fix-pal-bios-boot` change for the SCPH5502 Reserved Instruction / A0(40h)
failure, which is the actual PAL path. Do not patch the BIOS status table or add
a card/game shim.
