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

- Reference run recorded in `reference.md`: psxe logs the same `VSync: timeout`
  storm but renders Rayman's language-select screen with the same BIOS and disc.
  So the timeout is not the boot blocker, and the card/pad device layer matches
  a working reference.
- psx2 reaches the same TTY point but issues no CD command after `GetID` and
  never renders the game. Compare, in order: whether `PadInit` returns, what
  the game does right after it, and whether psxe issues a disc read there that
  psx2 does not.
- Do not patch `0x8914`, `0x75C0`, or the counter, and do not add a game shim.

Do not resume tasks 2.x until the above is decided.
