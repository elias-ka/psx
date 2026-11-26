# Tasks

## 1. Align the CD and device traces

- [ ] 1.1 Add a cycle stamp to the existing `--trace-cd` command, response,
  IRQ2, and sector lines. Verify a run still logs the same events in order.
- [ ] 1.2 Run SotN from the cue with `--trace-cd` and `--trace-dev` around the
  boot `Nop` (start near the first field) and record the cycle of the `Nop`,
  the last response read, and the start of the `8001A810` wait.

## 2. Identify the expected completion

- [ ] 2.1 Read `ps1_docs/cdr/cdromdrive.md` and
  `ps1_docs/kernelbios/cdrom-functions.md` for the response and IRQ sequence
  after a boot `Nop` and a BIOS CD init.
- [ ] 2.2 Find the writer of `80032D80` and the callback that should set it;
  record the address and the condition that is not met.
- [ ] 2.3 Check whether the emulator drops a response, raises IRQ2 for the
  wrong cause, or never delivers the completion the BIOS handler forwards.

## 3. Record the fix

- [ ] 3.1 Write the finding in `design.md` with the aligned cycle numbers and
  the named missing event.
- [ ] 3.2 Capture the fix as a separate change in `emulator/cdrom`. Do not
  change behavior in this change.

## 4. Verification

- [ ] 4.1 Build `psx2` and run
  `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`.
- [ ] 4.2 Confirm the added cycle stamps do not change emulated state or test
  results.

## Workflow follow-up

- Archive after the finding and the fix change are recorded.
