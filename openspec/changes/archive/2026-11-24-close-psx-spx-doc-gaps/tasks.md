# Tasks

## 1. MotorOn

- [x] 1.1 Rename `CDROM_CMD_STANDBY` to `CDROM_CMD_MOTORON` in `src/v2/cdrom.h` and its use in `src/v2/cdrom.cpp`, and confirm `src/v2` still compiles with no remaining `STANDBY` reference
- [x] 1.2 Replace the unconditional acknowledge/complete in the `07h` handler with the documented error paths — `80h` with no disc mounted, `20h` when `motor_on` is already set — leaving drive state untouched on both, and verify with `--trace-cd` against a mounted image that a second `07h` logs `error ... 20h`
- [x] 1.3 Confirm `07h` still starts a stopped drive: after `Stop`, a `07h` logs an acknowledge and completion and the status byte reports the motor bit
- [x] 1.4 Confirm `07h` during an active read leaves the read running: `--trace-cd` shows sector lines continuing after the error

## 2. Pause during a seek

- [x] 2.1 In the `09h` handler, post the `80h` error and return without touching `seeking`, `read_after_seek`, or `seek_timer` while `cdrom->seeking` is set, and verify the file compiles
- [x] 2.2 Verify a `SeekL` followed by an immediate `Pause` logs `error ... 80h` and that the seek still reaches its target, confirmed by the completion cause arriving afterward in `--trace-cd`
- [x] 2.3 Verify a `Pause` issued after the seek has completed still acknowledges and completes with the reading bit clear

## 3. Init coalescing

- [x] 3.1 Add `bool init_pending` to `Cdrom` in `src/v2/cdrom.h` and clear it in `cdrom_reset`
- [x] 3.2 Set the flag in the `0Ah` handler, clear it in `cdrom_deliver_response` when the queued completion is delivered, and return early with no response while it is set
- [x] 3.3 Verify with `--trace-cd` that two `0Ah` commands sent back to back log exactly one acknowledge and one completion, and that a later `0Ah` behaves normally

## 4. CDDA read gate

- [x] 4.1 Gate `ReadN`/`ReadS` on the track at `cdrom->target_lba`: when `disc_track_at` reports an audio track and `mode` bit 7 is clear, post the `40h` error and do not enter the seek
- [x] 4.2 Verify with `--trace-cd` that a `Setloc` into an audio track followed by `ReadN` logs `error ... 40h`, and that the same sequence after `Setmode` with bit 7 set logs an acknowledge and data-ready causes

## 5. DRAM_CTRL and the RAM mirror window

- [x] 5.1 Replace `bus_set_ram_mirror(bool)` with `bus_set_ram_mirror_size(Bus*, u32)` in `src/v2/bus.h` and `src/v2/bus.cpp`, keeping the bool helper as a wrapper over it so `src/v2/test_base.cpp` is unaffected, and verify the build
- [x] 5.2 Seed `io_regs` with `00000B88h` at `1F801060h` on machine reset so the register reads back the BIOS default
- [x] 5.3 Add the post-store hook in `machine_io_write` that recomputes the window from the assembled `1F801060h` word using the documented `/RAS0`/`/RAS1` size formula, and confirm a `1F801060h` write of `00000888h` shrinks the window to 2 MiB
- [x] 5.4 Confirm the default window is unchanged from today: after reset, a read of an address at 6 MiB still returns the same byte as the matching address at 0, using the existing BIOS boot path

## 6. Integration

- [x] 6.1 Build the targets with `cmake --build --preset x64-windows-rel --target psx2 psx2_test psx2_test_cpu psx2_test_peterlemon` and confirm no warnings or errors
- [x] 6.2 Run `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` and confirm every test passes
- [x] 6.3 Run `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt` and confirm the CPU suite still passes
- [ ] 6.4 Boot a disc image with `--cd` and `--trace-cd` and confirm the drive reaches the game's first read without unexpected `40h`/`80h` errors in the log

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Handle the register-naming pass recorded in the proposal as its own commit and change.
