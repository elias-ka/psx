# Tasks

## 1. Isolated baseline (archived SPU methodology)

- [ ] 1.1 Instrument TSC counters around `spu_sample_tick` / `voice_env_tick` temporarily (or reuse the archived profiling approach); run a 3,000-field game workload with JIT on and record envelope share of voice tick and SPU share of wall; verify counters print and total tick time is consistent with `--path game --profile`
- [ ] 1.2 Save the pre-change `psx_bench.exe` to `out/bench-baseline/`; remove temporary instrumentation (or keep it behind the existing profile counters if already present)

## 2. Envelope-mode specialization

- [ ] 2.1 Pack `env_mode` (Exp/Dec/Never bits) in `SpuVoice` (`src/emulator/spu.h`), written only in `voice_env_begin` and the Off reset (`src/emulator/spu.cpp`); verify the `psx` target builds
- [ ] 2.2 Implement outlined `voice_env_tick<Exp, Dec, Never>` (8 instantiations) dispatched once per tick on `env_mode`, with the division only in exponential-decreasing variants and no added branches on linear modes; verify `ctest --test-dir out/build/x64-windows -R psx --output-on-failure` SPU tests pass

## 3. Verification and evidence

- [ ] 3.1 Run `ctest --test-dir out/build/x64-windows -R psx --output-on-failure`; verify all tests pass (including `psx_spu_*`)
- [ ] 3.2 Interleaved baseline/candidate TSC A/B on the 3,000-field workload (>=5 sessions); verify envelope tick improves >=1.10x median, sample tick does not regress, and the common linear path shows no added-branch regression (the archived ~5% failure mode); if the gate fails, stop and record numbers without landing
- [ ] 3.3 Run `psx_bench --path game --profile` before/after; verify SPU section share does not regress beyond noise
- [ ] 3.4 Run three clean Release builds of the `psx` target before/after; verify post-change median within 1.10x of baseline per `BENCHMARK.md`
- [ ] 3.5 Record profile shares, A/B medians, outlined-vs-inlined decision, and outcome in `design.md`; run clang-format on changed files and verify no violations

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived result.
