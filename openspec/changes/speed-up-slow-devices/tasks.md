# Tasks

## 1. Profile the slow services

- [x] 1.1 Run the three games with `--profile`; record timer/SIO/CD sections, sync time, and service counts
- [x] 1.2 Identify duplicate IRQ syncs in the slow and SPU services and per-instruction SIO/CD step calls in precise mode

## 2. Implement the fast paths

- [x] 2.1 Add the idle early-out to `cdrom_step`
- [x] 2.2 Remove the duplicate CD-ROM sync from `machine_service_slow` and the duplicate SPU sync from `machine_service_spu`
- [x] 2.3 Guard SIO step calls on pending/maturing requests in both service paths
- [x] 2.4 Fast-path aligned 16-bit timer reads and four-byte CD-ROM data reads

## 3. Rejected experiments

- [x] 3.1 Restructure the timer gating computation into the gated branch; verify the timer section is unchanged and revert
- [x] 3.2 Consider growing the slow batch; reject it because the machine spec bounds timer latency at 768 cycles

## 4. Verification and evidence

- [x] 4.1 Run `ctest -R psx`; verify 20/20 pass, including timer/CD/SIO differential tests
- [x] 4.2 Run paired `--profile` game runs; verify the CD section improves in all nine pairs (-21% to -34% by game)
- [x] 4.3 Run clang-format on the changed files; verify no formatting violations

## Workflow follow-up

- Archive the change with the profile, measurements, and rejected alternatives recorded.
