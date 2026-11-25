# Status: paused, VBlank dispatch verified

Tasks 1.1-1.3 are complete: the VBlank path has been traced on both the NTSC
`SCPH1001.BIN` run and, after the PAL BIOS work, on a genuine PAL
`SCPH-102B.BIN` run with Rayman's own executable. The evidence is in
`conclusion.md`.

Verified on `SCPH-102B`:

- VBlank generates one `I_STAT` bit-0 request per frame; `I_MASK` keeps bit 0
  enabled and the CPU enters the `0x80000080` exception vector once per frame.
- The guest acknowledges the request itself and its own IRQ0 callback
  (`0x801B7654`) runs, bumping `0x801CE784` from 0 to 1.
- After that first call the callback never runs again, so the game's `VSync`
  wrapper (`0x801A7964..`) times out and logs `VSync: timeout`.
- Separately, the guest spins in the BIOS status poll at `0xBFC09144` scanning
  `0xA001B9D0..0xA001B9E0` for a `1` that never arrives.

The emulator is not dropping VBlank delivery or clearing the request on a
pad/card acknowledge, so the change's original hypothesis is rejected. The
remaining divergence is the guest's pad/card callback install path, which the
project rules exclude emulating, and the card handshake tracked by
`fix-card-pad-init`.

## Why this change stays paused rather than implemented

- A fix would have to force the BIOS VBlank handler or write the kernel counter,
  which this change forbids.
- The pad/card handshake is the earlier of the two blockers; resuming it is the
  way to get Rayman past `VSync: timeout`.

## Open follow-up

If `fix-card-pad-init` finds a real hardware/emulator gap in the SIO0 card/pad
handshake, re-run the `SCPH-102B` measurement above and re-check whether the
guest's IRQ0 callback resumes. Do not add emulator VBlank bookkeeping until that
re-run shows a missing or suppressed request.
