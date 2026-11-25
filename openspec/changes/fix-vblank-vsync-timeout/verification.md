# Verification

## SIO0 acknowledge/completion

Device trace after the fix, filtered to SIO0 and IRQ, with cycle stamps:

```text
sio  0x00004584 cycles=142316979 offset=0  write=true  value=0x00000001
sio  0x00004590 cycles=142317363 offset=10 write=false value=0x00003003
sio  0x000045A4 cycles=142317378 offset=10 write=true  value=0x30130000
irq  0x000045A8 cycles=142317379 offset=0  write=true  value=0xFFFFFF7F
irq  0x000045E4 cycles=142319236 offset=0  write=false value=0x00000001
```

The bit-7 acknowledge at `0x45A8` no longer completes the transfer or raises
IRQ7. Breaking at `0x45E4` after the deferred completion shows:

```text
I_STAT                  = 0x81
sio0.transfer_active    = 0
sio0.transfer_cycles     = 0
sio0.irq                = 1
sio0.ack_level          = 1
sio0.pending_byte       = 0x01
sio0.port[0].pad.phase  = 1
sio0.port[0].pad.ack    = 1
```

The pad poll's SIO0 side is healthy. The IRQ7 request belongs to the completed
byte, not to the acknowledge.

## Remaining VBlank failure (separate change)

The same session still shows the VBlank defect that this change does not claim
to fix:

- `breakpoint 0x8005A5E0` hits = 0 after multiple fields.
- `read 0x80079D9C 4` = `00000000`.
- The guest is in the BIOS pad-init loop at `0xBFC09188..0xBFC091B0`; the
  status words at `0xA001B9D0..0xA001B9EF` stay zero.
- A real disc boot on `SCPH1001.BIN` no longer emits `VSync: timeout` by
  600M cycles, but it does not reach gameplay; it stops in that pad-init loop.

Evidence and reproduction commands are in
[`follow-up.md`](follow-up.md); the work continues in
`fix-vblank-event-dispatch`.

## Build and tests

```powershell
cmake --build --preset x64-windows-rel --target psx2 psx2_dbg psx2_test psx2_test_cpu psx2_test_peterlemon
ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure
.\out\build\x64-windows\src\v2\psx2_test_peterlemon.exe --manifest roms\tests\peterlemon_cpu_tests.txt
```

- `ctest -R psx2`: 16/16 passed.
- PeterLemon: 29 ran, 29 passed, 0 failed.
- `psx2_test` SIO0 register checks pass.
