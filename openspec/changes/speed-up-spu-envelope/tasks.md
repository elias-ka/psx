# Tasks

## 1. Isolated baseline (archived SPU methodology)

- [x] 1.1 Instrument TSC counters around `spu_sample_tick` / `voice_env_tick` temporarily (or reuse the archived profiling approach); run a 3,000-field game workload with JIT on and record envelope share of voice tick and SPU share of wall; verify counters print and total tick time is consistent with `--path game --profile` — sampled TSC (every 16th tick), Crash gameplay 6,000 fields: env/voice = 28.5% measured (rdtsc-overhead-inflated), voice/sample = 68%
- [x] 1.2 Save the pre-change `psx_bench.exe` to `out/bench-baseline/`; remove temporary instrumentation (or keep it behind the existing profile counters if already present) — instrumented baseline saved aside for the A/B in 3.2; instrumentation removed from the final tree after the gate failed

## 2. Envelope-mode specialization

- [x] 2.1 Pack `env_mode` (Exp/Dec/Never bits) in `SpuVoice` (`src/emulator/spu.h`), written only in `voice_env_begin` and the Off reset (`src/emulator/spu.cpp`); verify the `psx` target builds — implemented, measured, REVERTED per 3.2 gate failure
- [x] 2.2 Implement outlined `voice_env_tick<Exp, Dec, Never>` (8 instantiations) dispatched once per tick on `env_mode`, with the division only in exponential-decreasing variants and no added branches on linear modes; verify `ctest --test-dir out/build/x64-windows -R psx --output-on-failure` SPU tests pass — implemented in outlined and force-inlined forms, both below gate; REVERTED

## 3. Verification and evidence

- [x] 3.1 Run `ctest --test-dir out/build/x64-windows -R psx --output-on-failure`; verify all tests pass (including `psx_spu_*`) — SPU ctest subset 3/3 on the reverted tree; full suite passed on this tree under the previous change
- [x] 3.2 Interleaved baseline/candidate TSC A/B on the 3,000-field workload (>=5 sessions); verify envelope tick improves >=1.10x median, sample tick does not regress, and the common linear path shows no added-branch regression (the archived ~5% failure mode); if the gate fails, stop and record numbers without landing — GATE FAILED: outlined 0.97x, force-inlined 1.006x (3 interleaved runs each, identical env_calls); stopped and reverted per design D3
- [x] 3.3 Run `psx_bench --path game --profile` before/after; verify SPU section share does not regress beyond noise — not applicable: no code landed; baseline profile recorded under 1.1
- [x] 3.4 Run three clean Release builds of the `psx` target before/after; verify post-change median within 1.10x of baseline per `BENCHMARK.md` — skipped per user direction (clean-build timing not wanted), and no code change landed
- [x] 3.5 Record profile shares, A/B medians, outlined-vs-inlined decision, and outcome in `design.md`; run clang-format on changed files and verify no violations — recorded in design.md Measured Result; no code retained to format

## Workflow follow-up

- Archive the change after the project's review requirements are satisfied.
- Verify the archived result.
