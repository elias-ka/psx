# Design

## Context

`machine_service_slow` runs at least every 768 CPU cycles (the machine spec
bounds slow-device latency at 768 cycles, so the batch cannot simply grow).
It calls `timers_step`, `sio0_step`, `sio1_step`, and `cdrom_step`, then
`machine_service_due` synchronizes the GPU, CD-ROM, and SPU IRQ levels and
updates the CPU line.

Profile mode, 3,000 fields, JIT on:

| Game | Timer | SIO | CD | Sync (all) | Services |
| --- | ---: | ---: | ---: | ---: | ---: |
| Rayman | 81-101 ms | 23-28 ms | 57-88 ms | 322-389 ms | 7.79M |
| Crash | 70-80 ms | 20-23 ms | 49-69 ms | 212-237 ms | 5.14M |
| SotN | 70-89 ms | 20-25 ms | 54-73 ms | 216-271 ms | 5.24M |

The profile timers themselves add a read pair per section, so these are upper
bounds; the relative A/B below is the evidence.

## Decisions

### D1 - Idle early-out in cdrom_step

`cdrom_step` returns immediately when all three timers are expired, no seek or
sector delivery is in flight, and nothing can become visible: either a cause is
already latched (queued responses and commands wait for software to clear it)
or both queues are empty and no command is executing. The condition is checked
before any timer is decremented, so pending timing is never frozen; a busy
command with an expired pickup timer, an active seek with an expired timer, or
a nonempty queue with no visible cause all take the full path.

### D2 - One IRQ sync per service pass

`machine_service_slow` no longer calls `sync_cdrom_irq`, and
`machine_service_spu` no longer calls `sync_spu_irq`. Both helpers have the
due-service pass as their only caller, which already synchronizes both levels
after all services and before `interrupts_update_cpu`, in the same pass. The
guest-visible ordering is unchanged: the CPU does not run between the services
and the sync section.

### D3 - Guard the SIO steps

`sio0_step` only acts when `irq_wait_cycles` is maturing or `irq` is latched;
`sio1_step` has no side effects and returns the latched IRQ. Both call sites
(the slow service and the precise `machine_step`) now check those conditions
first, so the per-step function calls disappear in the common idle case, which
is most instructions in precise mode.

### D4 - Read fast paths

Aligned 16-bit timer reads return the counter, mode, or target directly. The
mode read still captures the value before clearing `equf`/`ovff`, matching the
generic block path. Other widths and offsets keep the generic path.
`cdrom_read_word` copies four data bytes at once when at least four remain,
instead of four single-byte calls through the read switch.

## Measured result

`psx_bench --path game --profile`, 3,000 fields, JIT on, three alternating
pairs per game. CD section (includes the removed duplicate sync in the
baseline):

| Game | Baseline CD | Candidate CD | Pairs improved |
| --- | ---: | ---: | ---: |
| Rayman | 65 ms avg | 43 ms avg | 3/3 (-14, -28, -24 ms) |
| Crash | 51 ms avg | 34 ms avg | 3/3 (-20, -20, -11 ms) |
| SotN | 61 ms avg | 48 ms avg | 3/3 (-22, -4, -13 ms) |

Timer and SIO sections were unchanged within noise (the profile read-pair
overhead dominates the small SIO section). Total game time moved within host
variance; the CD section is the isolated evidence.

`ctest -R psx` passes 20/20, including the timer, CD-ROM command/sector, and
SIO differential tests.

## Rejected alternatives

- **Grow the slow batch beyond 768 cycles.** The machine spec requires timer
  interrupts no later than 768 cycles after their event. Rejected.
- **Restructure the timer gating computation.** Computing GATM/sync selection
  only inside the gated branch was neutral in the timer section and was
  reverted to keep the change minimal.
- **Skip `disc_read_sector` zeroing or double sector copies.** Sector reads
  are at most 75 per second; the 2,352-byte copies are negligible against the
  per-service overhead targeted here.

## Risks / Trade-offs

- The idle condition must stay in sync with `cdrom_step`'s pending work. Any
  new timed state added to the step path must be included in the condition or
  the early-out must be revisited.
- The SIO guards assume the step functions stay side-effect-free when idle:
  `sio0_step` only matures `irq_wait_cycles` while it is nonzero, and
  `sio1_step` only returns the latch.
