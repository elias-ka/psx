# Proposal

## Why

psx2 emits no sound. The SPU register window at `0x1F801C00..0x1F801DFF` currently
falls through to the generic `io_regs[]` array in `machine.cpp`, DMA channel 4 is
silently dropped by `dma_run_pending`, and the frontend has no audio device. Any
sideloaded binary that initializes the SPU and uploads a VAG sample therefore
plays nothing, and the boot/game progress that v2 is judged on loses half of its
observable output.

Adding a working SPU is what turns "the game runs" into "the game is playable".
It is also a prerequisite for every later audio feature (CD-DA, XA-ADPCM,
streamed dialogue), so the device, its timing contract, and its host output path
should be established once, correctly, before those are layered on.

## What Changes

- Add an SPU device (`src/v2/spu.{h,cpp}`) registered at `0x1F801C00` with a
  512 KiB sample RAM, the 24-voice register file, `SPUCNT`/`SPUSTAT`, manual and
  DMA transfer addressing, and power-on/reset behaviour.
- Decode SPU-ADPCM (VAG) blocks, apply the adaptive filter and the documented
  four-point gaussian interpolation, and advance each voice with its pitch
  counter.
- Implement the ADSR envelope (linear and exponential modes), `KON`/`KOF`, and
  `ENDX`, plus the noise generator, pitch modulation, and sweep volumes.
- Mix 24 voices with per-voice and main volume, and feed 44.1 kHz signed 16-bit
  stereo frames to a host sink callback.
- Advance the SPU from `machine_step` at the exact ratio of 768 CPU cycles per
  audio sample, so audio timing follows instruction time like every other
  device.
- Add DMA channel 4: RAM to SPU RAM (write) and SPU RAM to RAM (read), gated by
  the `SPUCNT` transfer mode.
- Add SDL3 audio output to the frontend: one `SDL_AudioStream` at 44100 Hz S16
  stereo, fed from the core sink, converted by SDL to the device rate.
- Add a headless SPU ROM harness (`psx2_test_spu`) that runs the existing SPU
  test binaries with a capture sink and can dump WAV files for listening.

**Out of scope** (explicitly deferred to later changes):

- Reverb (`ps1_docs/spu/soundprocessingunitspu.md`, *SPU Reverb Registers*,
  *Formula*, *Examples*). Output is dry only.
- SPU interrupts (`IRQ9`), capture buffers, and `SPUSTAT` bit 11. Games that
  stream samples through SPU IRQs will not work yet.
- CD-DA and XA-ADPCM audio input. `cdrom.cpp` currently consumes realtime audio
  sectors without decoding them and `PLAY` never produces audio; wiring CD audio
  into the SPU is its own change.
- The `DEV4_DELAY` 32-bit write halfword-loss glitch. Register writes are
  modeled as reliable.
- Exact bit-level agreement with reference captures. The target is faithful
  structure (documented tables, documented envelope shape, integer mixing), not
  sample-exact emulation.

## Capabilities

### New Capabilities

- `emulator/spu`: the SPU device — register window, sample RAM and transfer
  interface, VAG playback with interpolation, ADSR envelope, noise, pitch
  modulation, voice flags, mixing to the host sink, and its reset state.

### Modified Capabilities

- `emulator/machine`: the per-step device list gains the SPU, which advances by
  the CPU step's cycle count at 768 cycles per audio sample.
- `emulator/dma`: channel 4 (SPU) transfers become supported instead of being
  cleared without effect.

## Impact

Affected code:

- `src/v2/spu.h`, `src/v2/spu.cpp` (new), added to the `psx2_base` target.
- `src/v2/machine.h`, `src/v2/machine.cpp`: `Spu` member, register dispatch for
  `0xC00..0xDFF`, `spu_step` in the step loop, reset wiring, audio sink in
  `MachineConfig`.
- `src/v2/dma.h`, `src/v2/dma.cpp`: `DMA_CHANNEL_SPU`, channel-4 transfer
  handler, and the `SPUCNT` transfer-mode gate.
- `src/v2/frontend_sdl.h`, `src/v2/frontend_sdl.cpp`: `SDL_INIT_AUDIO`, audio
  stream open/push/close.
- `src/v2/main.cpp`: audio sink plumbing, `--no-audio` flag, `SDL_INIT_AUDIO`
  only when a window opens.
- `src/v2/spu_test_runner.cpp` (new), `src/v2/CMakeLists.txt`, and
  `roms/tests/spu_tests.txt` for the ROM harness.

Dependencies: SDL3 `release-3.4.20` (already vendored through CPM). No new
third-party code.

Validation ROMs already present in the tree:

- `roms/tests/JaCzekanski-ps1-tests/spu/test/test.exe` — register access widths
  and readback.
- `roms/tests/JaCzekanski-ps1-tests/spu/memory-transfer/memory-transfer.exe` —
  `TSA`, data FIFO, `SPUCNT` transfer modes, `SPUSTAT` handshake, DMA4.
- `roms/tests/JaCzekanski-ps1-tests/spu/stereo/stereo.exe` — hard-panned voices.
- `roms/tests/PeterLemon-PSX/SPU/PlayADPCMSample/PlayADPCMSample.exe` — one
  looping VAG, with the source `sample.adpcm`.
- `roms/tests/PeterLemon-PSX/SPU/PlaySong/PlaySong.exe` — real music playback.

Hardware references: `ps1_docs/spu/soundprocessingunitspu.md`,
`ps1_docs/cdr/cdromformat.md` (ADPCM filter tables and decode pseudo-code),
`ps1_docs/system/iomap.md` (`1F801C00h..1F801DFFh`), and
`ps1_docs/system/dmachannels.md` (channel 4).
