# Spec Delta

## REMOVED Requirements

### Requirement: Frame scratch resets every frame

**Reason**: The frame-scratch arena had no consumers. No emulator code
allocated from it, and the only functions that cleared it
(`machine_frame_begin()` and `machine_run_frame()`) were unreachable because
every entry point steps manually to poll the BIOS TTY hook. Runners were also
passing their own work arena as the machine's frame scratch, so the clear
would have freed live test data.

**Migration**: Callers that need temporary storage allocate from an arena they
own and bound the lifetime there (`ScratchGuard`, `scratch_begin` /
`scratch_end`, or `arena_clear` at the owner's boundary). `machine_create()`
takes only the persistent arena; no emulated state moves. This removes a
never-executed lifetime rule, not observable emulator behavior.
