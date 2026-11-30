# Tasks

## 1. Game benchmark

- [x] 1.1 Add `--bios`, `--cd`, `--frames`, `--press button@field`, `--report N`, and `--shot PATH` to `src/tools/benchmark.cpp`; verify `psx_bench --path game --cd ... --bios ... --frames 600` boots and reports ms/field and fields/s
- [x] 1.2 Route scripted buttons through `MachineConfig::pad_input` and the SIO0 poll; verify Start then Cross reaches the N. Sanity Beach scene in a `--shot` snapshot
- [x] 1.3 Add the game path to `--help` and record the exact Crash Bandicoot baseline command and numbers in `design.md`; verify the documented command runs as written
- [x] 1.4 Record the 9,000-field baseline in speed buckets (ms/field, fields/s, cycles/s); verify repeated runs on the reference machine agree within 10%

## 2. JIT block-boundary bookkeeping

- [x] 2.1 Replace the per-op pc/exception/delay-slot writes with one block-end restore and the helper `next_pc` contract in `src/emulator/jit_x64.cpp`; verify `psx_test` differential cases and the PeterLemon CPU manifest
- [x] 2.2 Emit the per-op stop state for device stores, including delay-slot stores, and keep exception stops on the `take_exception` state; verify the device-store and fastmem JIT differential tests
- [x] 2.3 Measure the ALU JIT path after bookkeeping; verify the differential suites pass and record the rate in `design.md`

## 3. JIT block chaining

- [x] 3.1 Add `jit_chain_entry` to `CachedBlock`, emit a chain entry that skips the root frame, and store it at compile time; verify normal-entry differential tests still match and the JIT path still runs
- [x] 3.2 Resolve compiled successors inline at the block end with pc, entry, generation, map, and paranoid checks, falling back to `cpu_jit_chain`; verify observation-PC, interrupt, generation-flush, and uncompiled-block cases
- [x] 3.3 Verify chaining does not change guest state on the full CPU suite and raises the documented ALU JIT rate to at least 200 million cycles/s; record the measured rate in `design.md`

## 4. Scheduler batch

- [x] 4.1 Set `MACHINE_DEVICE_BATCH_CYCLES` to 256, update the machine spec text, and keep the GPU, SPU, DMA, and budget deadlines unchanged; verify `ctest -R psx` and the memory-transfer timing assertions
- [x] 4.2 Measure the 9,000-field game workload and the loading bucket; verify device totals are unchanged and record the delta in `design.md`

## 5. DMA bulk RAM transfers

- [x] 5.1 Add direct RAM word read/write helpers and use them for GPU upload/list headers, GPU-to-RAM, CD-ROM, SPU, MDEC, and OTC spans, keeping the device side effects and per-word fallback; verify the DMA tests and a disc boot
- [x] 5.2 Verify the CD loading bucket and the gameplay bucket improve without a fault, mirror, or MADR/BCR regression; record both in `design.md`

## 6. Rasterizer fast paths

- [x] 6.1 Add a solid/untextured span path with no dither, semi, mask, or active tags, and select the semi/mask/dither loop once per span; verify the GPU golden-image suite and a byte-identical pixel-tag dump
- [x] 6.2 Hoist texture-window, page, depth, and CLUT state out of the textured span loop while preserving wrapping and mask rules; verify the texture-window and CLUT GPU manifests and the N. Sanity Beach snapshot
- [x] 6.3 Measure the textured gameplay bucket; record the raster share and the resulting field rate in `design.md`

## 7. SPU voice loop

- [x] 7.1 Skip envelope and sweep work for idle or non-playing voices and keep one mix accumulator with a single output clamp; verify the SPU golden-audio and register suites
- [x] 7.2 Measure `PlaySong`/`PlayADPCM` and the Crash field workload; verify audio output is unchanged and record the SPU cost in `design.md`

## 8. GTE follow-up (conditional)

- [x] 8.1 If the measured game profile still shows the GTE normalization loops, replace them with intrinsic-equivalent bit operations; verify the PeterLemon GTE manifest and `psx_test` GTE cases. Otherwise record in `design.md` that the GTE is below the measurement threshold

## 9. Integration

- [x] 9.1 Build `psx`, `psx_sdl`, `psx_bench`, and all test binaries with the Release preset; verify the build has no warnings from the changed files
- [x] 9.2 Run `ctest -R psx`, the PeterLemon CPU manifest, the GPU manifest, the SPU manifests, and the JIT differential cases; verify all pass
- [x] 9.3 Run the documented Crash workload for 9,000 fields and verify at least 180 fields/s average on the reference machine; record the final numbers in `design.md`
- [x] 9.4 Verify the final N. Sanity Beach snapshot and the field pixel-tag dump match the pre-change references, then commit each subsystem separately

## Workflow follow-up

- Archive the change after the implementation and benchmark evidence are reviewed.
