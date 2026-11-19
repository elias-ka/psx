# Tasks

## 1. Device skeleton and register window

- [x] 1.1 Add `src/v2/spu.h` and `src/v2/spu.cpp` with the SPU base/size constants, the `SpuVoice`/`Spu` structs, a `u16 regs[0x200]` register file covering `0x1F801C00..0x1F801FFF`, and `spu_init`/`spu_reset` that clear RAM, registers, FIFO, noise, and voices. Document the register map, the 768-cycle sample constant, and each deliberate deviation from `ps1_docs/spu/soundprocessingunitspu.md` in the header comment. Verify: `cmake --build --preset x64-windows-rel --target psx2_base` compiles with no warnings.
- [x] 1.2 Wire the device into the machine: add `Spu spu` to `Machine`, allocate 512 KiB of sample RAM from the persistent arena in `machine_create`, dispatch `0xC00..0xFFF` to `spu_read`/`spu_write` from `machine_io_read`/`machine_io_write`, call `spu_reset` from `machine_reset`, and add a `spu_step(&machine->spu, cycles)` call to `machine_step`. Verify: `cmake --build --preset x64-windows-rel --target psx2 psx2_test psx2_test_cpu` succeeds and `psx2 --headless <bios>` still reaches the sideload hook.
- [x] 1.3 Implement the register access widths: halfword and word reads/writes through `regs[]`, byte reads from the addressed half, odd byte writes ignored, even byte writes applied with the byte duplicated. Verify: `openspec` scenario coverage is exercised by the next task.
- [x] 1.4 Add `roms/tests/spu_tests.txt` with an entry for `roms/tests/JaCzekanski-ps1-tests/spu/test/test.exe`, using completion marker `Done,` (the ROM prints `Done,` then executes an invalid opcode on purpose), and record its expected TTY log under `roms/tests/`. Verify: `./out/build/x64-windows/src/v2/psx2_test_cpu --bios roms/SCPH1001.BIN --manifest roms/tests/spu_tests.txt` passes with no output mismatch.

## 2. Sample RAM transfer interface and DMA channel 4

- [x] 2.1 Implement the transfer interface: `TSA` stores an address in 8-byte units and latches an internal current address that increments during transfers, the data FIFO accepts up to 32 halfwords, and manual-write mode drains the FIFO to RAM. Verify: `roms/tests/JaCzekanski-ps1-tests/spu/memory-transfer/memory-transfer.exe` manual-write test passes under the manifest.
- [x] 2.2 Implement `SPUCNT` (`0x1F801DAA`) and `SPUSTAT` (`0x1F801DAE`): store control bits, apply bits 0-5 to the status register at the next sample tick, and report the transfer-busy flag at bit 10. Verify: the `testControlBitsAreCopiedToStatusRegister` case in `memory-transfer.exe` passes and the suite prints `Done.` without reporting a stuck busy flag.
- [x] 2.3 Add `DMA_CHANNEL_SPU = 4` to `dma.h`, start transfers from `dma_write` for channel 4, and implement `dma_run_spu` in `dma.cpp` for burst and request modes in both directions, reusing `dma_finish_channel`. Gate movement on the SPU's applied transfer mode matching the direction. Verify: `memory-transfer.exe` DMA read/write, timing, and sync-mode-0 tests pass, and `memory-transfer` no longer reports a mismatch.
- [x] 2.4 Add a `ram-sandbox` boot smoke entry (`roms/tests/JaCzekanski-ps1-tests/spu/ram-sandbox/ram-sandbox.exe`). The ROM is an interactive sandbox with no completion marker and no DMA traffic until a button is pressed, so the entry only asserts that the ROM loads and prints its banner with no `[ERROR]` line; `memory-transfer` remains the functional DMA4 test. Record its expected TTY log. Verify: the entry passes under the manifest.

## 3. VAG playback and interpolation

- [x] 3.1 Implement SPU-ADPCM block decoding: 16-byte blocks, 28 samples, shift from the low header nibble, adaptive filter coefficients from `ps1_docs/cdr/cdromformat.md` (*Pos/neg Tables*), and the loop-start/loop-end/repeat flag rules from `ps1_docs/spu/soundprocessingunitspu.md`. Cache the decoded block per voice with the documented `LSAX` write-while-keyed-off behaviour. Verify: `PlayADPCMSample` produces non-zero captured frames instead of silence.
- [x] 3.2 Implement the pitch counter: accumulate the pitch register once per frame, select the sample from the counter's integer part, and interpolate with the literal 512-entry gaussian table and `bit4..11` index from *4-Point Gaussian Interpolation*. Apply pitch clamping at `0x3FFF`. Verify: a capture of `PlayADPCMSample` at pitch `0x1000` and `0x0800` differs in sample consumption, observed by frame counts between loop repeats in the dump.
- [x] 3.3 Create the `psx2_test_spu` target (`src/v2/spu_test_runner.cpp`) with a capture sink that records delivered frames, a `--manifest`, `--bios`, and `--dump-wav <dir>` option writing 44.1 kHz S16 stereo WAV, plus an assertion that captured RMS is above a floor and peak is below clipping. Verify: `cmake --build --preset x64-windows-rel --target psx2_test_spu` succeeds and `psx2_test_spu --help` lists the options.
- [x] 3.4 Add a `PlayADPCMSample` manifest entry to a new `roms/tests/spu_audio_tests.txt` consumed by `psx2_test_spu`, asserting produced frames and non-silence, and dump a WAV into a temporary directory for listening. Verify: the entry passes and the dumped WAV is audibly the bundled `sample.adpcm`.

## 4. Envelopes, voice flags, and voice status

- [x] 4.1 Implement `ADSR1`/`ADSR2` decoding and `adsr_step` per *Envelope Operation depending on Shift/Step/Mode/Direction*, including exponential modes, phase inversion, the step counter, and the documented clamp of shift values above 26. Precompute `AdsrStep` and `CounterIncrement` when a phase begins. Verify: a capture of a linear attack followed by key-off shows a monotonic rise then a monotonic fall to zero.
- [x] 4.2 Implement `KON`/`KOF` pending bits applied at the next sample tick, resetting the envelope to zero on key on and entering release on key off. Verify: the `PlayADPCMSample` capture becomes silent after the ROM's key-off, and `ENVX` reads zero afterwards.
- [x] 4.3 Implement `ENDX` status: cleared on key on, set on loop end, cleared again on the next key on. Verify: a manifest assertion after the ROM loops reports the end flag set, and a second key-on clears it.

## 5. Mixer and host audio output

- [x] 5.1 Implement mixing: per-voice envelope and left/right volume products, 24-voice `i32` accumulation, main-volume scaling, saturation to `i16`, and forced silence while `SPUCNT` enable or unmute is clear. Verify: `stereo.exe` produces a left-heavy capture for its left-panned voice and a right-heavy one for the right-panned voice.
- [x] 5.2 Add the optional audio sink to the core: `SpuAudioFn`/`SpuAudioSink` in `spu.h`, a 256-frame staging buffer flushed on fill and at field end, and a `SpuAudioSink*` in `MachineConfig` that `main.cpp` supplies through a `HostInput`-style struct. Verify: `psx2_test_spu` captures frames in chronological order and a run with a null sink still completes a field.
- [x] 5.3 Add SDL3 audio to the frontend: `SDL_INIT_AUDIO` alongside video, one `SDL_OpenAudioDeviceStream` at 44100 Hz S16 stereo, push through `SDL_PutAudioStreamData`, prefill three blocks of silence before resuming the device, and drop the oldest queued samples when `SDL_GetAudioStreamQueued` exceeds four field periods. Verify: `psx2 --exe roms/tests/PeterLemon-PSX/SPU/PlaySong/PlaySong.exe` is audible and lip-sync-free over a minute of playback.
- [x] 5.4 Add `--no-audio` and keep `--headless` device-free, and update the `--help` text. Verify: `psx2 --help` lists `--no-audio`, and `psx2 --headless <bios>` never opens an audio device.

## 6. Noise, pitch modulation, and sweep volume

- [x] 6.1 Implement the shared 16-bit LFSR noise generator with the documented clock schedule from `SPU Noise Generator`, and route `NON` voices through it scaled by the envelope. Verify: a noise-mode capture is non-zero and varies between frames while a non-noise voice with zero sample data stays silent.
- [x] 6.2 Implement `PMON` pitch modulation, scaling a voice's pitch step by the previous voice's output using the documented sign expansion, `SAR 15`, and `0x3FFF` clamp. Verify: a capture with a loud modulator on voice N-1 shows a changing sample-consumption rate on voice N.
- [x] 6.3 Implement sweep volume for `VOLL`/`VOLR` bit 15 set, including direction, phase, shift, step, and the exponential slowdown rule. Verify: a capture initialised with an increasing sweep rises in level across its duration and a decreasing sweep falls.

## 7. Integration

- [x] 7.1 Run the full suite on a clean build: `cmake --build --preset x64-windows-rel --target psx2 psx2_test psx2_test_cpu psx2_test_peterlemon psx2_test_gpu psx2_test_spu` followed by `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`, and confirm `psx2_peterlemon_cpu` and `psx2_gpu` are unaffected.
- [x] 7.2 Register the SPU manifests with CTest next to the existing `psx2_*` tests so `psx2_spu_registers` and `psx2_spu_audio` run when their ROMs and BIOS are present. Verify: `ctest --test-dir out/build/x64-windows -N -R spu` lists both tests.
- [x] 7.3 Confirm no allocation occurs after `machine_create` by running a field with the sink active under the debug build and checking the arena position is unchanged across frames. Verify: `arena_pos` sampled before and after a field is identical.
- [x] 7.4 Re-read `specs/emulator/spu/spec.md` against the finished device and update the spec delta if any implemented behaviour diverges; never leave a requirement unverified. Verify: `openspec validate spu-core --strict` passes and every requirement has a matching ROM check or capture assertion noted in the change.

## Workflow follow-up

- Archive the change after review, confirming the `emulator/spu` capability and the `emulator/machine` / `emulator/dma` deltas are reflected in the main specs.
