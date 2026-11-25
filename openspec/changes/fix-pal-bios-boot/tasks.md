# Tasks

## 1. Reproduce and snapshot the first PAL fault

- [x] 1.1 Boot `SCPH5502.BIN` with `--debug-json 0 --debug-wait` and run in bounded chunks to the first `0x8005A2F4` execution or the A0 dispatcher; record CP0 `CAUSE`/`EPC`/`BadVAddr`, the A0 table entry at `0x300`, and the stack/return addresses.
  - Stop at `0x8005A2F4` after 82,747,642 cycles (frame 146); `ra=0x80030010`, `sp=0x801FFDC8`, A0 table `0x300=0xBFC0D8E0`. After `step 1`: `PC=0x80000080`, `CAUSE=0x28` (RI), `EPC=0x8005A2F4`, `BadVAddr=0`.
- [x] 1.2 Disassemble the faulting word and read the BIOS source at `0xBFC422F4`; compare the relocated range `0x800468FD..0x80098000` with `0xBFC2E8FD..` and record whether the bytes match.
  - `0x8005A2F4=0x0053DE3E` (undefined SPECIAL), `0x8005A2F0=0x83FE5689` (`lb`). RAM equals ROM over 333,571 bytes except the last 15 bytes, because the copy length is `0x67FF0` from `0xBFC18000` to `0x80030000`.
- [x] 1.3 Trace the caller/return path that reaches the fault and identify whether it is a corrupted function pointer, a bad jump, a relocation mismatch, or CPU exception/instruction-fetch behavior.
  - Boot code (`0xBFC06FF0`) copies the shell image (`memcpy` at `0xBFC02B50`, `len=0x67FF0`), flushes the cache (`0xBFC01920`, `0xFFFE0130=0x1E988`), and `jalr`s `0x80030000`. The shell stub's `jal 0x8005A2F0` targets ROM `0xBFC422F0`, which holds 16-bit x86 code, not MIPS.
- [x] 1.4 Record the root cause in `design.md` or a change note; verify the conclusion with the disassembly, memory comparison, and hash evidence.
  - Root cause: `roms/SCPH5502.BIN` is the known-bad dump `e56ec1b027e2fe8a49217d9678f7f6bb` (TOSEC `[b]`, `psx-bios-package` `CORRUPT_ROMS`). No emulator defect. See `design.md` and `verification.md`.

## 2. Fix the PAL boot

No emulator fix applies: the fault is corrupt ROM data. Reclassified as follow-up
validation with a genuine PAL BIOS.

- [x] 2.1 ~~Implement the confirmed CPU/bus/relocation fix~~ No fix applies; EPC/exception entry already behave correctly.
- [x] 2.2 ~~Verify `SCPH5502.BIN` reaches the shell~~ Not achievable with this image. Verified instead that `SCPH-102B.BIN` (PAL, MD5 `de93caec13d1a141a40a79f5c86168d6`) reaches the shell.
- [x] 2.3 Verify Rayman (Europe) on a genuine PAL BIOS progresses beyond the old A0 hang; record the first new stop point.
  - Boots `SYSTEM.CNF`, loads `SLES_000.49`, prints `PS-X Control PAD Driver Ver 3.0`, then hits the pre-existing `VSync: timeout` loop.
- [x] 2.4 Verify the NTSC `SCPH1001.BIN` boot and the existing SIO0 acknowledge behavior are unchanged.
  - `SCPH1001.BIN` still boots and loads the shell; no SIO0 code changed.

## 3. Regression and documentation

- [x] 3.1 `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`: 16/16 passed.
- [x] 3.2 PeterLemon manifest: 29 ran, 29 passed.
- [x] 3.3 No new debug command was needed; the existing `bp`, `regs`, `read --file`, `disas`, and `trace last-pcs` commands covered the trace.
- [x] 3.4 Commands and responses recorded in `verification.md`.

## Workflow follow-up

- Archive the change as an investigation with no emulator change; the `emulator/cpu` spec delta is withdrawn because the described behaviour was already correct.
- Recommend a reference `SCPH5502.BIN` (`32736f17079d0b2b7024407c39bd3050`). Re-run the PAL gate if one becomes available.
- Resume `fix-vblank-event-dispatch` for Rayman's `VSync: timeout`, which now reproduces on a genuine PAL BIOS.
