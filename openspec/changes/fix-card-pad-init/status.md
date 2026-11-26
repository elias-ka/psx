# Status: pad probe timing is the blocker

Tasks 1.1-1.3 remain complete. The SIO0/card and CD-ROM changes are implemented
and register-level verified. The remaining device defect is the SIO0 controller
request timing, exposed by the BIOS `PAD_init2` probe; it is tracked by
`complete-sio0-pad-card` section 3.

## New evidence (Rayman PAL, `SCPH-102B`)

- **The BIOS card driver does start.** With the new SIO0 model, the chain-1
  handler runs the card transfer routine `0x4D6C` at frame 852, which calls
  `0x6380` and sets the card-active flag `0x75C0` to 1. A pad-only game never
  calls `_card_info`, so the table stays untouched until the driver is
  activated.
- **The BIOS shell boot completes.** The shell reads `SYSTEM.CNF`, loads
  `SLES_000.49`, and the game prints `PS-X Control PAD Driver Ver 3.0`.
- **The BIOS pad probe misses IRQ7.** With a sideloaded `SLES_000.49`, the probe
  writes `01h` at `0x4584` and the pad replies `FFh` (the documented Hi-Z reply
  to the address byte). The kernel writes `CTRL.4` at `0x45A4` 399 cycles later
  and clears `I_STAT` bit 7 at `0x45A8`. It then polls `I_STAT` bit 7 at
  `0x45E4`/`0x4614` and reads only `0x1` (VBlank). It times out at `0x4950`,
  stores `FFh` as the reply, and returns `FFFFh`. At the stop: `sio0.irq=0`,
  `ack=0`, pad phase 1, `I_STAT=0x1`, `STAT=0x0500`. The pad never receives
  `42h`.
- The request had been raised five service passes (~20 cycles) after the reply,
  so the kernel's stale-IRQ acknowledge at ~400 cycles cleared it and nothing
  re-raised it. The hardware docs put IRQ7 at ~1500 cycles after the byte; the
  request must land after the measured acknowledge.
- **The auto-ack is still set, but it is not the pad blocker.**
  `ChangeClearPAD` (`0x8914`) stays 1 after `StartPAD2`/`StartCARD2` and the
  kernel's pad/card handler acknowledges IRQ0 at `0x4A1C`. The attached-pad
  reference run reaches Rayman's language-select screen with the same value.
- A static scan of `SLES_000.49` finds no `lw ..., 0x16C(...)` access to the B0
  table, so the game does not re-disable auto-ack through the documented
  function.

## Reading

The card model, SIO0 transport, `/ACK` latch, and card packet endings are
correct at the register level. The remaining device defect is the controller
request window: it must arrive after the kernel's stale acknowledge (~400
cycles) and before its request timeout. Until it does, `PadInit` fails, the game
retries and draws "PLEASE INSERT A STANDARD SONY PLAYSTATION CONTROLLER INTO
PORT 1", and the card scan is never reached.

The counter crawl and `VSync: timeout` are still attributed to the kernel
auto-ack. Re-measure them after the pad is detected, because the game's VBlank
path may change once `PadInit` succeeds.

## Next step

- Apply `complete-sio0-pad-card` section 3: a ~1500-cycle controller request
  window, sticky until CTRL.4.
- Rerun `PAD_init2`: it must send `42h`, read `41h`/`5Ah`, and stop the game's
  retry loop.
- The 320x256 scanout is **not** black: at frame 1978 the screenshot shows the
  "PLEASE INSERT..." message. The earlier note was captured with `GP1(03h)`
  display off.
- Reference: the attached-pad run reaches the language-select screen; the
  no-pad run shows the same slow counter as psx2.
- Do not patch `0x8914`, `0x75C0`, or the counter, and do not add a game shim.

Do not resume tasks 2.x until the SIO0 request window lands and `PAD_init2`
detects the pad. Then re-measure the VBlank/counter path.
