# Status: card scan is not the blocker

Tasks 1.1-1.3 remain complete. The SIO0 and CD-ROM device changes
(`complete-sio0-pad-card`, `complete-cdrom`) are implemented and validated at
the register level; their only open acceptance gate is the game's first frame.

## New evidence (Rayman PAL, disc boot, `SCPH-102B`)

- **The BIOS card driver does start.** With the new SIO0 model, the chain-1
  handler runs the card transfer routine `0x4D6C` at frame 852, which calls
  `0x6380` and sets the card-active flag `0x75C0` to 1. The earlier "`0x81h` is
  never sent / status words stay zero" observation was taken before this point
  and is not a defect: a pad-only game never calls `_card_info`, so the table
  stays untouched until the driver is activated.
- **The BIOS shell boot completes.** The shell reads `SYSTEM.CNF`, loads
  `SLES_000.49`, and the game prints `PS-X Control PAD Driver Ver 3.0`.
- **The remaining freeze is the guest auto-ack path.** `ChangeClearPAD`
  (`0x8914`) stays 1 after `StartPAD2`/`StartCARD2`, the VSync counter
  `0x801CE784` stays 1, and the kernel's pad/card handler acknowledges IRQ0 at
  `0x4A1C` every frame. The game makes no further `ChangeClearPAD` call after
  `PadInit` (breakpoint on `0x43D0` fires only during startup), so its
  `HookEntryInt` dispatcher at `0x801B78F0` never sees IRQ0.
- A static scan of `SLES_000.49` finds no `lw ..., 0x16C(...)` access to the
  B0 table, so the game does not re-disable auto-ack through the documented
  function.

## Reading

Device-side SIO0/card behavior now matches the reference and the specs: the
transport, ACK split, IRQ7 gating, and card packet endings are correct and
verified. The unfixed part is why this BIOS/driver combination leaves
`ChangeClearPAD` enabled for a game that installs a raw IRQ0 hook. That is guest
BIOS/pad-driver behavior, which the project rules exclude from emulation.

## Next step

- Reference run in `reference.md`: psxe logs the same `VSync: timeout` storm but
  renders Rayman; in psx2, forcing `ChangeClearPAD` (`0x8914`) to 0 advances the
  counter, starts disc reads (`last_data_lba=0xE09`), switches display to
  320x256, and renders the game's anti-piracy screen.
- A synchronous SIO0 exchange with a sticky controller request was implemented
  and measured: the driver still sets `ChangeClearPAD=1` at frame ~882, the
  counter still stops at 1, and the VSync deadlock is unchanged. The transfer
  model is therefore not the blocker.
- Exact psx2 timeline: the game calls `ChangeClearPAD(0)` at frame 231
  (`ra=0x800689C4`); at frame ~881 `PAD_init2` (`0x609C`) prints the driver
  banner, calls `StartPAD2` (`0x4B90`) unconditionally on its valid-type path,
  and returns 2. `StartPAD2` sets `0x8914` to 1.
- The remaining question is a policy one: the kernel's pad/card VBlank handler
  acknowledges IRQ0 while a game `HookEntryInt` hook is installed and starves
  that hook. Fixing it means either a documented exception in the guest-side
  kernel behavior, outside the project's "no BIOS internals" rule, or accepting
  that such games stay blocked.
- Do not patch `0x8914`, `0x75C0`, or the counter, and do not add a game shim.

Do not resume tasks 2.x until the above is decided.
