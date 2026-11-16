# Tasks

## 1. Add the GTE core

- [x] 1.1 Add `src/v2/gte.h` with the data registers, control registers, command fields, and the public reset/read/write/execute entry points. Verify the register packing and storage widths match `ps1_docs/cpu/gte/geometrytransformationenginegte.md`.
- [x] 1.2 Add `src/v2/gte.cpp` with the register readers/writers, including sign extension, SXYP move-on-write, IRGB/ORGB conversion, LZCS/LZCR, FLAG masking, and the FIFO movement. Verify data and control round-trips through MFC2/MTC2/CFC2/CTC2.
- [x] 1.3 Implement the 44-bit MAC checks, IR/IR0/SXY/SZ/RGB saturation, FLAG bit 31, and the UNR reciprocal division. Verify the divide overflow path sets FLAG bits 17 and 31 and returns 0x1FFFF.

## 2. Implement the command set

- [x] 2.1 Implement RTPS, RTPT, NCLIP, AVSZ3, and AVSZ4. Verify the SXY/SZ FIFOs, SZ3, screen X/Y, IR0, MAC0, and OTZ results, including `sf` and `lm` variants.
- [x] 2.2 Implement MVMVA, SQR, and OP. Verify every `mx`/`v`/`cv` combination, the far-color translation quirk, the reserved matrix, and the `sf`/`lm` variants.
- [x] 2.3 Implement NCS, NCT, NCCS, NCCT, NCDS, NCDT, CC, CDP, DCPL, DPCS, DPCT, INTPL, GPF, and GPL. Verify the color FIFO, IR1-IR3, CODE, and the triple/DPCT repetition order.
- [x] 2.4 Implement COP2 command dispatch on the real opcode bits, with `sf`, `lm`, `mx`, `v`, and `cv` latched from the instruction. Verify reserved opcode numbers are ignored without touching registers.

## 3. Wire COP2 into the CPU

- [x] 3.1 Replace `Cpu::cop2[32]` with the `Gte` struct and reset it in `cpu_reset`. Verify the machine state is still arena-owned and has no new allocation.
- [x] 3.2 Implement MFC2/CFC2 through the existing load-delay path and MTC2/CTC2 as direct writes. Verify the one-instruction delay and the control-register `+32` mapping.
- [x] 3.3 Implement LWC2/SWC2 as real aligned word transfers with CU2 checks, address errors, and bus faults. Verify they read and write the GTE data registers instead of being no-ops.
- [x] 3.4 Implement BC2F/BC2T as always-branch/never-branch with a delay slot. Verify the CU2 check still raises the coprocessor-unusable exception.

## 4. Build and validate

- [x] 4.1 Add `gte.h`/`gte.cpp` to `src/v2/CMakeLists.txt` and build `psx2`, `psx2_test`, `psx2_test_cpu`, `psx2_test_peterlemon`, and `psx2_test_gpu`. Verify there are no build errors.
- [x] 4.2 Add the `gte-test-all` entry to `roms/tests/cpu_tests.txt` and register the manifest with CTest when `roms/SCPH1001.BIN` is present. Verify the suite reports 1150 passed and 0 failed.
- [x] 4.3 Run `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`. Verify `psx2_base`, `psx2_test_cpu_help`, `psx2_jaczekanski_cpu`, `psx2_peterlemon_cpu`, and `psx2_gpu` pass.
- [x] 4.4 Run the BIOS SCE splash and confirm no BIOS-specific display/offset workaround is present. Record that the SONY wordmark is visible again and that the remaining splash limitation is outside the GTE scope.

## 5. Close out

- [x] 5.1 Remove all temporary trace/probe instrumentation and verify `git diff -- src/v2` contains only the GTE/COP2 integration.
- [x] 5.2 Update the change artifacts with the implemented register/command behavior and the remaining timing limitations. Verify `openspec validate implement-gte --strict` passes.
