# Status: pad probe and card init complete

Tasks 1.1-1.3 and 2.1-2.4 are complete. The remaining device defect was the
SIO0 controller request window; it is now implemented in `src/v2/sio0.cpp`:

- `SIO0_TRANSFER_CYCLES` is 1500, counted in CPU cycles from each acknowledged
  byte (`irq_wait_cycles`).
- `CTRL.4` clears a request that is already raised but does not cancel a
  pending countdown, so the kernel's stale acknowledge at ~400 cycles cannot
  swallow the request.
- The request stays set until `CTRL.4`; `sio0_step` returns it on every service
  pass.

## Evidence

- `bp add 0x80004950` (the BIOS pad-probe timeout) had **0 hits** over a
  600M-cycle Rayman boot. The boot reached the card-init scan at `0xBFC0918C`
  instead of the timeout.
- A longer run passed the card-init loop, left the BIOS, and reached frame 2441
  at PC `801B7FC8` (loaded game RAM).
- The screenshot at frame 2441 shows Rayman's language-select screen
  (English/Français/Deutsch), matching the reference run with a pad attached.
  The "PLEASE INSERT A STANDARD SONY PLAYSTATION CONTROLLER" screen no longer
  appears.
- `0xA001B9D0..0xA001B9E7` is no longer all zero after the loop; the BIOS table
  advances and the loop returns.
- `psx2_base` passes, including the formatted card read, write, ID, and
  bad-checksum cases; PeterLemon reports 29/29; full `ctest` reports 16/16.

## Remaining, separate

`VSync: timeout` and the slow counter (`0x8914 = 1`, `0x801CE784`) are the
kernel auto-ack path, not the pad probe. The reference shows the same crawl
with no pad; revisit them in `fix-vblank-event-dispatch` after this change is
archived.

No game shim and no direct write to `0x8914`, `0x75C0`, or the counter.

## Workflow note

This implementation also covers `complete-sio0-pad-card` tasks 3.1-3.3 and
provides the `PAD_init2` evidence for its 3.5. That change still needs its own
task/status reconciliation before archive.
