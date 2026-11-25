# Design

## Context

See `proposal.md` — Why. Two device models need to catch up with the refreshed
documentation: the CD-ROM command layer (`src/v2/cdrom.cpp`) and the bus's RAM
mirror configuration (`src/v2/bus.cpp`).

Both already have the state these behaviors need. `Cdrom` tracks `motor_on`,
`seeking`, `read_after_seek`, `mode`, and a queued response list that is drained
one cause at a time. `Bus` already computes its page map from `ram_mirror_size`
and exposes a rebuild path. Neither needs new allocation or new timing.

Reference: `ps1_docs/cdr/cdromdrive.md` (Init, MotorOn, Pause, Read),
`ps1_docs/system/memorycontrol.md` (DRAM_CTRL), `ps1_docs/system/iomap.md`.

## Goals / Non-Goals

**Goals**

- Make the four CD-ROM behaviors observable without changing the existing
  cause/response ordering or sector pacing.
- Turn `1F801060h` into a real register whose bank-size field drives the mirror
  window, while keeping the reset state byte-identical to today's behavior.

**Non-Goals**

- No new timing model. The new errors post immediately, like every other command
  error.
- No console-region model, so the region-mismatch read gate stays out (see
  proposal, out of scope).
- No change to the on-die MMIO partial-write rule, which the memory-control block
  inherits from the existing shared handler.

## Decisions

### Init coalescing uses a flag cleared at completion delivery

`Init` currently pushes an acknowledge and a completion into the response queue.
A second `Init` written after software clears the acknowledge but before the
completion is promoted runs while the first completion is still queued — that is
precisely the window the documentation describes.

Add `bool init_pending` to `Cdrom`: set when the `Init` handler runs, cleared in
`cdrom_deliver_response` when the queued completion is actually delivered. The
`Init` handler returns early, posting nothing, while the flag is set.

*Alternatives:* scanning the pending queue for a `CDROM_CAUSE_COMPLETE` entry
cannot distinguish an Init completion from any other command's, and adding a
per-response tag widens the response struct for one use. The flag is a single
bool cleared on the only path that matters.

### Pause inspects the seek state instead of guessing at phases

The documentation says Pause fails during *certain phases* of a seek and does not
name them. We cannot model phases we cannot observe, and cancelling a seek is
definitely wrong. The decision is to fail for the whole seek window: while
`seeking` is set, `Pause` posts `80h` and leaves `seeking`, `read_after_seek`,
and the seek timer untouched.

This covers both cases the documentation does name — explicit `SeekL`/`SeekP` and
the implicit seek of `ReadN`/`ReadS`/`Play` — because all three set the same
`seeking` flag. It is deliberately coarser than hardware: a Pause arriving in the
last portion of a seek would succeed on real hardware and errors here.

### MotorOn errors are evaluated before the motor is touched

`MotorOn` checks in the documented order: with no disc mounted the drive is
already inert (an existing requirement), so the handler guards that case with
`80h` for a future runtime-eject path; motor already on → `20h`; otherwise start
the motor and post acknowledge then completion. The error paths leave `stat`,
`reading`, and `playing` untouched, which is what the documentation's "does
simply ignore that attempt" note requires.

The enum constant is renamed `CDROM_CMD_STANDBY` → `CDROM_CMD_MOTORON` in the same
edit, since the old name encodes the myth the documentation now debunks.

### The CDDA gate is evaluated from the Setloc target at command time

`ReadN`/`ReadS` run an implicit seek before any sector exists, so there is no
sector to inspect when the command executes. The gate resolves the track at
`cdrom->target_lba` via `disc_track_at` and errors with `40h` when that track is
an audio track and `mode` bit 7 (CDDA) is clear.

*Alternatives:* checking `disc_read_sector` inside `cdrom_deliver_sector` would
be closer to hardware for a read that *enters* an audio track mid-stream, but it
would post the error asynchronously, after data-ready causes have already been
promised, and would need a stop-reading path. The command-time check matches the
spec scenario, is deterministic, and keeps the delivery loop unchanged.

### DRAM_CTRL is plain storage plus a mirror-size recompute

`1F801000h..1F801020h` is currently covered by the shared byte-store handler
`machine_io_write`. Rather than register a competing region, the handler gains a
post-store hook: when the write range intersects `1F801060h..1F801064h`, it reads
the assembled 32-bit word out of `io_regs` and recomputes the mirror window.

Recomputing from the stored bytes, not from the incoming value, keeps partial
writes correct for free.

`bus_set_ram_mirror(bool)` becomes `bus_set_ram_mirror_size(Bus*, u32)`; the bool
form stays as a thin wrapper so the existing test call keeps working.

Bank math follows `memorycontrol.md` directly:

```
  ras0 = 1MB << (((v >> 9) & 1) << 1 | ((v >> 11) & 1))
  ras1 = 1MB << (((v >> 8) & 1) << 1 | ((v >> 11) & 1))
  window = ras0 + (bit10 ? ras1 : 0)
```

Reset writes `00000B88h` into the register, which yields an 8 MiB window — the
same value `BUS_RAM_MIRROR_SIZE` hardcodes today, so no behavior changes until
software writes the register.

## Risks / Trade-offs

- **Over-broad Pause rejection** → A game that pauses in the final cycles of a
  seek now gets `80h` where hardware succeeds. Mitigation: the emulated seek is
  short (`CDROM_SEEK_CYCLES`), and the documented example uses are the same
  window; revisit if a title regresses.
- **Command-time CDDA gate is coarser than hardware** → A read that starts on a
  data track and crosses into an audio track is still served. Mitigation:
  accepted; a cross-track read is not a documented usage, and the alternative
  costs an async error path.
- **Mirror window can shrink below physical RAM** → A 1 MiB bank configuration
  makes the mirrors disappear while the 2 MiB buffer still exists. That is
  faithful, but `dma_address_in_ram` inherits the smaller window, so a DMA to a
  now-unmapped address raises a DICR bus error. Mitigation: that is the documented
  hardware outcome; the bus already faults on those addresses.
- **`Init` coalescing assumes serialized command execution** → If a future change
  lets commands run while a cause is visible, the flag can be cleared by the wrong
  completion. Mitigation: the invariant is stated here and in the code comment.

## Migration Plan

No data or on-disk format changes. `CDROM_CMD_STANDBY` has no external callers
beyond `cdrom.cpp`, so the rename lands with the behavior change in one commit.
Rollback is reverting the commits; the spec deltas describe the new behavior and
would need reverting too.

## Open Questions

- Whether `GetQ` (`1Dh`) is worth implementing — deferred, no known consumer in
  the current test set.
