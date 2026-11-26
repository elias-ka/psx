# Tasks

## 1. Foundations: bus partial writes and CPU exceptions

- [x] 1.1 Pass the untruncated GPR and the access width through `bus_write8/16`
  into `dispatch_write`, and shift the full word for `RegionKind::OnDie`;
  keep width masking and decomposition for RAM, BIOS, scratchpad, and `Sbus*`
  (`src/v2/bus.cpp`, `src/v2/cpu.cpp`). Verify with `psx2_dbg` that a byte store
  to `1F8010F0h` writes the shifted full word (matching
  `ps1_docs/system/partialwordwrites.md`) and that
  `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` passes.
- [x] 1.2 Execute a COP2 command before vectoring an interrupt taken at it when
  the next instruction is not a delay slot, leaving `EPC` on the command
  (`src/v2/cpu.cpp`; `ps1_docs/cpu/cpuspecifications.md`, "Interrupts vs GTE
  Commands"). Verify `psx2_test_cpu --manifest roms/tests/cpu_tests.txt
  gte-test-all` and `psx2_test_peterlemon --manifest
  roms/tests/peterlemon_cpu_tests.txt` still pass.
- [x] 1.3 Keep COP0 r16-r31 in bounds as 32 scratch cells, set `Cause.CE` for
  coprocessor-unusable exceptions, implement `BC0F`/`BC0T`, and raise CpU for
  `lwc0`/`swc0` (`src/v2/cpu.cpp`, `src/v2/cpu.h`;
  `ps1_docs/cpu/cpuspecifications.md`). Verify with `psx2_test_cpu --manifest
  roms/tests/cpu_tests.txt cop` and a `psx2_dbg` read of COP0 r16 after a
  write.
- [x] 1.4 Build `psx2`, `psx2_dbg`, `psx2_test`, `psx2_test_cpu`, and
  `psx2_test_peterlemon`, and record the group-1 results in
  `verification.md`.

## 2. SPU: mixing, rates, interrupts, and CD input

- [x] 2.1 Widen the main-volume and CD contributions to 64 bits and clamp once
  at the output (`src/v2/spu.cpp`; `ps1_docs/spu/soundprocessingunitspu.md`,
  mixer). Verify with `psx2_test` (SPU cases) and a full-volume multi-voice WAV
  capture that shows clipping instead of sign inversion.
- [x] 2.2 Implement the all-ones ADSR and sweep rate before shift clamping and
  the negative-phase sweep saturation at `-8000h`, plus `VOLXL`/`VOLXR`
  readback (`src/v2/spu.cpp`). Verify with `spu_test_runner` cases for rate
  `0x7F` and a negative-phase sweep.
- [x] 2.3 Add interrupt source 9, STATX bits 6-10, and the voice-IRQA/transfer
  request with ATTR bit 6 acknowledge (`src/v2/spu.cpp`, `src/v2/spu.h`,
  `src/v2/interrupts.h`). Verify with `psx2_dbg fields spu` showing the IRQ
  state and a `psx2_test` case asserting `I_STAT` bit 9.
- [x] 2.4 Advance the CD source every output frame regardless of the I2SA enable
  bit and zero the output of a non-playing modulator (`src/v2/spu.cpp`).
  Verify with a CD-DA WAV capture that resumes at the correct position after
  toggling the input enable.
- [x] 2.5 Build `psx2`, `psx2_test`, and `psx2_test_peterlemon`; run
  `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`.

## 3. GPU: upload state, mask, status, GP1 decode, lines

- [x] 3.1 Clear `copy_active` and the copy index on GP1(01)
  (`src/v2/gpu.cpp`; `ps1_docs/gpu/display-control-commands-gp1.md`). Verify
  with a `gpu_test_runner` case that starts an `0xA0` upload, aborts it, and
  then draws a polygon.
- [x] 3.2 Route `0xA0` and `0x80` writes through a shared pixel writer that
  applies set-mask and check-mask per halfword, leaving `0x02` unaffected
  (`src/v2/gpu.cpp`; `ps1_docs/gpu/rendering-attributes.md`). Verify with a
  `gpu_test_runner` masked-copy case.
- [x] 3.3 Report IDLE/WFEP/DREQ correctly while an upload waits for image data
  (`src/v2/gpu.cpp`; `ps1_docs/gpu/status-register.md`). Verify by reading
  GPUSTAT through `psx2_dbg` during a paced upload and with a
  `gpu_test_runner` status case.
- [x] 3.4 Decode the full GP1 command byte, ignore `40h..FFh` except the
  `50h/90h/D0h` info alias, and leave state untouched (`src/v2/gpu.cpp`).
  Verify that `GP1(40h)` and `GP1(C0h)` no longer reset the GPU in
  `psx2_dbg`.
- [x] 3.5 Blend line and polyline commands when their semi-transparency bit is
  set (`src/v2/gpu.cpp`, `src/v2/raster.cpp`;
  `ps1_docs/gpu/render-line-commands.md`). Verify with a golden-image line
  case.
- [x] 3.6 Build `psx2`, `psx2_dbg`, and `psx2_test`; run the GPU runner and
  `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`.

## 4. CD-ROM and disc

- [x] 4.1 Make `Play` use the pending `Setloc`/current position, enter a seek
  phase, and report seeking before playing (`src/v2/cdrom.cpp`;
  `ps1_docs/cdr/cdromdrive.md`, Play/SeekP). Verify with `psx2_test` CD-ROM
  cases and a `--trace-cd` run of `Setloc`+`Play` from mid-track.
- [x] 4.2 Test CDDA with `Setmode` bit 0 instead of bit 7 and update
  `test_cdrom_command_edges` (`src/v2/cdrom.cpp`). Verify a 1x/2x matrix where
  only bit 0 enables audio reads.
- [x] 4.3 Continue a read without a new `Setloc`, fix `GetlocL` after a ReadN
  acknowledge, and make `GetlocP` describe the newest decoded sector
  (`src/v2/cdrom.cpp`). Verify with `psx2_test` location cases and a two-ReadN
  trace.
- [x] 4.4 Decode real-time XA-ADPCM into the CD audio source, honour
  `Setfilter`, and set `HSTS` bit 2 (`src/v2/cdrom.cpp`;
  `ps1_docs/cdr/cdromdrive.md`, "Playing XA-ADPCM Sectors"). Verify with a
  `--trace-cd` run of a filtered XA stream and a WAV capture that is no longer
  silent.
- [x] 4.5 Implement `GetQ` with the ten Q bytes and peak byte
  (`src/v2/cdrom.cpp`). Verify with a `psx2_test` GetQ case using a synthesised
  Q payload.
- [x] 4.6 Accept `MODE2/2336` cue tracks and address INDEX 00 pregaps
  (`src/v2/disc.cpp`; `ps1_docs/cdr/cdromfileformats/diskimages.md`). Verify
  with a 2336 cue fixture and a pregap read that returns the next track's
  index 0.
- [x] 4.7 Boot Rayman from the disc image on `roms/SCPH-102B.BIN` past the
  shell, record the CD trace and first-frame evidence in `verification.md`,
  and run `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`.

## 5. SIO and memory cards

- [x] 5.1 Gate the SIO0 exchange on `CTRL.TXEN` and `/CS`, and keep a reset
  transfer inactive (`src/v2/sio0.cpp`; `ps1_docs/sio/serialinterfacessio.md`,
  "Transfers require reprogramming"). Verify with a `psx2_test` case that
  writes DR after reset and observes no reply.
- [x] 5.2 Verify the unsupported-card-command path replies with the flag and no
  further `/ACK` against `complete-sio0-pad-card`; fix it only if that change
  has not already done so (`src/v2/memory_card.cpp`). Verify with the existing
  bad-command test.
- [x] 5.3 Add `card_path[2]` and `pad_present[2]` to `MachineConfig`, load a
  128 KiB image into the arena buffer at creation, and write it back on clean
  shutdown (`src/v2/machine.h`, `src/v2/machine.cpp`, `src/v2/memory_card.cpp`,
  frontend shutdown). Verify with a formatted `.mcd`: boot the BIOS card
  manager, save a block, restart, and see the block.
- [x] 5.4 Populate both ports independently and return `FFh`/no `/ACK` from an
  empty port (`src/v2/machine.cpp`, `src/v2/sio0.cpp`). Verify a port-1 pad
  poll and a port-2 card poll through `psx2_dbg` or the frontend.
- [x] 5.5 Build `psx2`, `psx2_dbg`, and `psx2_test`; run the SIO0 and
  memory-card tests plus `ctest -R psx2`.

## 6. Expansion port

- [x] 6.1 Fill the dummy expansion read to the access width (`FFh`, `FFFFh`,
  `FFFFFFFFh`) and keep writes discarded without a bus error
  (`src/v2/machine.cpp`; `ps1_docs/pio/expansionportpio.md`). Verify with
  `psx2_dbg` reads of `1F000000h`, `1F802000h`, and `BFA00000h`.
- [x] 6.2 Confirm the BIOS still reads the DEV0 header/POST without matching an
  ID and that a disc boot reaches the loaded executable; record the trace in
  `verification.md`.

## 7. Cleanup, low-severity items, and spec reconciliation

- [ ] 7.1 Fix the low GPU items: clear the GP1(10) info latch on a VRAM read,
  honour the read width on GPUREAD, latch GP1(09), gate writes on DFE in 480i,
  and buffer a partial odd-width upload row (`src/v2/gpu.cpp`,
  `src/v2/raster.cpp`). Verify with `gpu_test_runner` and `psx2_test`.
- [ ] 7.2 Fix the low CD items: Play report packets, `GetlocP` one-sector
  offset, stopped-motor/seek location errors, CHPRST keeping the motor, and the
  ISO mode hint (`src/v2/cdrom.cpp`, `src/v2/disc.cpp`). Verify with `psx2_test`
  and a `--trace-cd` run.
- [ ] 7.3 Fix the low CPU/GTE/MDEC items: CAUSE software interrupt lines,
  TAR/BT, GTE MTC2 landing and MAC0 truncation, and MDEC status bit 30
  (`src/v2/cpu.cpp`, `src/v2/gte.cpp`, `src/v2/mdec.cpp`). Verify with
  `psx2_test_cpu --manifest roms/tests/cpu_tests.txt cop` and the GTE manifest.
- [x] 7.4 Record the deliberate limitations (timer `GATM` 0/2, expansion
  relocation/sizes, DMA5, SPU reverb/capture) in `design.md` or the owning
  spec so the audit's "missing" list is answered.
- [x] 7.5 Add the amidog binaries to `roms/tests/cpu_tests.txt` and verify
  `psx2_test_cpu --manifest roms/tests/cpu_tests.txt` runs them.
- [ ] 7.6 Reconcile the remaining spec/doc conflicts found by the audit (SPU
  disabled-vs-CD wording, GPU bit 13/Y2/bit 31, CD GetID/RESULT/partial
  acknowledge, bus expansion rows) as small follow-up spec edits, and record
  each decision.

## Workflow follow-up

- Archive `complete-sio0-pad-card` before this change, or fold its remaining
  SIO0 tasks here; do not archive two deltas against the same requirements.
- Build every target and run `ctest --test-dir out/build/x64-windows -R psx2
  --output-on-failure`, the PeterLemon manifest, and the disc boot before
  archiving.
- Sync the modified specs during archive and keep `verification.md` current.
