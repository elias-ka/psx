# Tasks

## 1. Widen the slow-device batch

- [x] 1.1 Set `MACHINE_DEVICE_BATCH_CYCLES` to 768 and update the machine spec's batch and timer-latency bounds; verify `openspec validate widen-device-batch --strict`
- [x] 1.2 Run `ctest -R psx` and the PeterLemon manifest; verify every test passes with the 768-cycle batch
- [x] 1.3 Run the documented Crash 3,000-field workload with 256- and 768-cycle binaries alternately; verify the 768 run is at least 5% faster overall and record both ratios in `design.md`

## Workflow follow-up

- Archive the change after the implementation and benchmark evidence are reviewed.
