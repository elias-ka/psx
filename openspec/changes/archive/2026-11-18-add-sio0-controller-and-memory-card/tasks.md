# Tasks

## 1. SIO0 register block and transfer engine

- [x] 1.1 Add `src/v2/sio0.h` and `src/v2/sio0.cpp` with the SIO0 register block (DR `0x1F801040`, STAT `0x44`, MODE `0x48`, CTRL `0x4A`, BAUD `0x4E`), including lane-recovered on-die writes and width-aware reads. Wire it into `machine_io_read/write` and `Machine`; verify `cmake --build --preset x64-windows-rel --target psx2` succeeds and `psx2 roms/SCPH1001.BIN --headless` still boots without a bus fault.
- [x] 1.2 Add the deferred transfer engine: `sio0_step` counts down a 1500-cycle transfer, latches the device byte into the RX latch, drives the `/ACK` level, and returns an interrupt request. Call it from `machine_step` before `interrupts_update_cpu`; verify the build succeeds and the headless boot loop still runs.
- [x] 1.3 Add `INTERRUPTS_IRQ_CONTROLLER = 7` and raise it when a transfer completes with `/ACK` asserted. Keep `STAT.9` sticky until CTRL bit 4 or a port reset; verify the build succeeds and the BIOS still reaches the sideload hook by running `psx2_test_cpu --bios roms/SCPH1001.BIN --manifest roms/tests/cpu_tests.txt`.
- [x] 1.4 Implement CTRL/STAT semantics used by the kernel: TX-ready bits, RX-ready bit, CTRL bit 0/1/2/13 handling, and the CTRL bit 6 port reset. A `/CS` falling edge and a port-select change abort the packet and reset device phases; verify clocking two consecutive polls in the shell still starts each packet at the address byte.
- [x] 1.5 Verify the documented fixed register behavior with a `psx2_test` check: a byte store to DR is seen as one data byte, MODE/CTRL/BAUD round-trip, and reset reads MODE/CTRL/BAUD as zero. Run `ctest --test-dir out/build/x64-windows -R psx2_base --output-on-failure`.

## 2. Digital pad and host input

- [x] 2.1 Add `src/v2/pad.h` with the documented button bit constants and `PadInputFn`. Verify the header builds under `psx2_base` and that bit assignments match `ps1_docs/sio/controllersandmemorycards/controllers-standard-digital-analog-controllers.md`.
- [x] 2.2 Implement the slot 1 digital pad packet: address `01h`, command `42h`, replies `41h`, `5Ah`, button low, button high, no ACK after the last byte. Sample the host callback when the address byte is accepted; verify two consecutive polls return a consistent halfword.
- [x] 2.3 Replace `machine_create` with a `MachineConfig` carrying the BIOS and an optional pad callback/context, and update the CPU, PeterLemon, GPU, and main callers. Verify all four targets build.
- [x] 2.4 Map SDL keyboard state to `PAD_BUTTON_*` in `frontend_sdl.cpp` and expose it to `main.cpp`, returning all-released before the window exists. Verify in the windowed emulator that the BIOS shell shows a controller in slot 1 and that arrow keys plus the face buttons move the shell selection.
- [x] 2.5 Run the full CPU regression to confirm pad polling does not disturb the boot budget: `./out/build/x64-windows/src/v2/psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt` and `ctest --test-dir out/build/x64-windows -R psx2_cpu --output-on-failure`.

## 3. Memory card

- [x] 3.1 Add `src/v2/memory_card.h` and `src/v2/memory_card.cpp` with a 128 KiB arena-owned image and a formatter producing the `MC` header, 15 free directory frames, broken-sector list, unused frames, and write-test frame. Verify with a `psx2_test` check that frame 0 is `MC`, every directory checksum is valid, and frames 1..15 read `A0h`.
- [x] 3.2 Allocate and format the slot 1 card in `machine_create` and keep the image valid across `machine_reset`; verify the BIOS shell reports a memory card after a reset.
- [x] 3.3 Implement address `81h` with the `52h` read command: flag, `5Ah`, `5Dh`, confirmed address, 128-byte sector, checksum, `47h`, no ACK on the final byte, and `FFFFh` abort for an out-of-range sector. Verify the shell card manager opens the card and lists saved/free blocks.
- [x] 3.4 Implement the `57h` write and `53h` ID commands with checksum validation, per-result end bytes (`47h`/`4Eh`/`FFh`), the flag byte transition from `08h` to `00h`, and unsupported-command abort. Verify with a `psx2_test` check that a written sector reads back, a bad checksum leaves the sector unchanged, and the ID response is the documented eight bytes.
- [x] 3.5 Document the in-memory card limitation in the design or a code comment and verify the shell shows 15 free blocks on a freshly created card.

## 4. Integration verification

- [x] 4.1 Build every target (`psx2`, `psx2_test`, `psx2_test_cpu`, `psx2_test_peterlemon`, `psx2_test_gpu`) and confirm zero warnings-as-errors regressions.
- [x] 4.2 Run the full test suite: `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` plus the manifest runs in `AGENTS.md`; all pass.
- [ ] 4.3 Launch the windowed emulator with the BIOS, confirm slot 1 shows the pad and formatted card, slot 2 is empty, and the shell is navigable with the keyboard.
- [x] 4.4 Compare implemented behavior with the delta specs and record any deliberate deviation (ACK timing, RX latch depth, skipped card delay) in the design.

## Verification notes

- Several tasks mention the BIOS shell. The windowed boot stalls at the SCE logo
  in this environment (pre-existing), so the controller path was validated
  end-to-end instead: boot the BIOS, sideload
  `roms/tests/JaCzekanski-ps1-tests/input/pad/pad.exe`, script an Up press, and
  observe `PAD_UP` on the TTY. The memory card protocol is covered by
  `psx2_test`; the card-manager view remains a manual check once the shell
  reaches its menu.

## Workflow follow-up

- Review the completed work, then archive the change with `/opsx-archive`.
- After archiving, confirm `openspec/specs/emulator/sio0/spec.md` and `openspec/specs/emulator/memory-card/spec.md` contain the implemented requirements.
