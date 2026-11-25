# Conclusion: VBlank dispatch is not the defect

## Earlier trace (NTSC `SCPH1001.BIN`)

The resumed trace shows that the missing `F2000003` event is not an emulator
dispatch failure:

- `0x18BC` (VBlank wrapper) and `0x1B44` (`DeliverEvent`) run.
- `0x1B44` scans the EvCB table at `0xA000E028`; only `F4000001` and `F0000011`
  card events are open.
- `OpenEvent` (B(08), `0x1D8C`) is called only for those card events; the game
  never calls `OpenEvent(F2000003, 2)`.
- The pad/card VBlank callback `0x4A1C` runs 88 times in the same window and
  clears IRQ0. That is the game's actual VBlank consumer.
- `0x5000` (the card driver callback reached from `0x4A1C`) runs but does not
  start a card poll; the card status table at `0xA001B9D0..B9EF` stays zero.
- The kernel VSync counter at `0x80079D9C` stays zero because no `F2000003`
  handler was registered. The game does not use that counter.

## Verified again on a genuine PAL BIOS (`SCPH-102B`)

Run: `psx2 --headless --no-audio --exe SLES_000.49 --break-at-entry
--debug-json 0 --debug-wait roms/SCPH-102B.BIN` (Rayman's own executable), then
walk past the entry breakpoint and measure one frame at a time.

- **VBlank is generated and delivered every frame.** Stopped at frame 617 the CPU
  is at the exception vector `0x80000080` with `I_STAT=0x1` (VBlank), `I_MASK=0xD`
  and `cpu_line=0x400`. Breakpoint counts across one frame (616 -> 617):
  one exception-vector entry, while the guest acknowledges `I_STAT` back to 0 in
  between.
- **The guest's own IRQ0 callback runs.** Breakpoint at `0x801B7654` fires with
  `a0=1` (IRQ0), `a1=0x1F801070` (`I_STAT`), `ra=0x801B795C`, and the counter at
  `0x801CE784` goes `0 -> 1`.
- **It then stops being called.** Over the next ~500M cycles the exception vector
  keeps taking one entry per frame and `I_STAT` keeps being acknowledged, but the
  `0x801B7654` breakpoint never fires again and `0x801CE784` stays `1`.
- **The game is stuck in its own VSync wrapper.** Sampling during those runs puts
  the PC in `0x801A7964..0x801A79F4`: the wrapper loads `0x801CE9B0` (next
  target), compares it with `0x801CE784`, and when the counter is behind it logs
  the `VSync: timeout` string at `0x8012A138` from `0x801A79E0`. That is the
  message seen in the disc-boot log.
- The dispatch loop is guest code: `0x801B78F0..0x801B7968` walks 11 IRQ bits,
  tests `I_STAT & I_MASK & bit`, acknowledges with `I_STAT &= ~bit` (`sh`), and
  `jalr`s the callback table entry. The first callback lands at `0x801B7654`;
  later frames reach the loop but not the callback.

## Reading

VBlank requests reach the guest, and the emulator acknowledges nothing on the
guest's behalf: `I_STAT`/`I_MASK` show a pending IRQ0 each frame and the guest
clears it. The change's hypothesis - that the emulator drops VBlank dispatch or
that a pad/card acknowledge clears the VBlank request - is not supported.

What stops is the guest's own callback registration: after the first frame the
game's IRQ0 chain no longer calls `0x801B7654`, so its `VSync` counter freezes
and the library wrapper prints `VSync: timeout`. That bookkeeping lives in the
pad/card driver install path (`PadInit`, `InitCARD`, `HookEntryInt`), not in
VBlank delivery, and the project rules exclude emulating that BIOS/kernel
callback machinery.

Forcing the BIOS VBlank handler or writing the counter would be a BIOS shim,
which this change forbids. No emulator VBlank change is justified by the trace.

## Remaining blocker

The same runs show the guest entering the BIOS status poll at
`0xBFC09144`/`0xBFC09190`, which scans `0xA001B9D0..0xA001B9E0` for a `1` that
never arrives. That is the card/pad handshake already tracked by
`fix-card-pad-init`, and it is where the pad driver would finish installing its
VBlank service.

## Refinement (do not treat this change as fully closed)

A later run found the part that still needs an answer. Once Rayman calls
`PadInit` (`PS-X Control PAD Driver Ver 3.0`), the low-RAM pad/card handler
`0x4A1C` becomes the entry-int consumer and acknowledges IRQ0 itself, while the
game's own dispatcher at `0x801B78F0` is no longer reached. That is why
`0x801CE784` freezes even though IRQ0 keeps arriving once per frame.

So: VBlank *requests* are not dropped, but whether the pad/card handler should
displace the game's entry-int hook is unresolved. The next step is to trace the
`0x4A1C` path and the `HookEntryInt` chain, not to add VBlank bookkeeping. Track
that under `fix-card-pad-init`.

