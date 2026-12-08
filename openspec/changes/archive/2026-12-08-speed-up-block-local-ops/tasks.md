# Tasks

## 1. Profile and baseline

- [x] 1.1 Run Rayman, Crash Bandicoot, and Symphony of the Night with the JIT off and record tier shares; verify the block interpreter is the dominant CPU tier (64-67% of wall)
- [x] 1.2 Instrument per-`BlockOp` counts and sampled TSC, plus Nop run lengths and block lengths; verify the game is dominated by Nop, Lw, Bne, Addiu, Sw, Slt, Lui, and Jal, and that Nop runs are almost all length 1
- [x] 1.3 Save a baseline `psx_bench.exe` for paired comparisons

## 2. Local-op codegen

- [x] 2.1 Add `BLOCK_OP_LOCAL` to the cached-op flags and set it in `decode_cached_op`; verify the runner's hot classification is a single flag test
- [x] 2.2 Remove the per-local-op `current_pc`, `exception_taken`, `in_delay_slot`, and `cycles` stores; pass the current PC to the branch link handlers and materialize `current_pc`/`cycles` at block end and side exit
- [x] 2.3 Add local fetch cycles directly to `cycles_total`; verify `block_cpu.cycles` still matches single-step for blocks ending in a local op and for blocks ending in a load/store

## 3. Rejected experiments

- [x] 3.1 Try a Nop fast path before the local check; verify it regresses the Rayman block tier from 198.5M to 159.9M cycles/s and discard it
- [x] 3.2 Try conditional pending-load bookkeeping; verify it does not beat the unconditional copy (200.6M vs 192.8M on Rayman) and discard it

## 4. Verification and evidence

- [x] 4.1 Run `ctest -R psx`; verify 20/20 pass, including the block differential suite, PeterLemon 29/29, JaCzekanski CPU/GTE 3/3, and the GPU/SPU suites
- [x] 4.2 Run paired block-tier comparisons on Rayman, Crash, and SotN; verify the candidate wins every pair and the medians improve by 3.3%, 3.8%, and 4.6%
- [x] 4.3 Run `tools/bench_interpreter_pairs.py` on the ALU manifest; verify the candidate median is above the baseline (1.234x observed, host noise noted)
- [x] 4.4 Run clang-format on the changed files; verify no formatting violations remain

## Workflow follow-up

- Archive the change with the measured result and the rejected experiments recorded.
