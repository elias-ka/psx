# Proposal

## Why

The refreshed psx-spx pages (`ps1_docs/cpu/cpuspecifications.md` and
`ps1_docs/system/memorycontrol.md`) now spell out what a COP0 `SR.IsC` access
does. With cache isolation on, an access never reaches memory or the
scratchpad, never raises a bus error, and lands in the i-cache code-word or tag
storage selected by BCC. The emulator currently drops isolated stores but lets
isolated loads run through the normal bus path, so an isolated load can read
the scratchpad, touch I/O, or fault. That contradicts the documented behavior
the BIOS cache flush relies on.

## What Changes

- Add a minimal i-cache model to `Cpu`: 4 KiB of code words and 256 tag lines.
- Route isolated accesses by BCC: `IS1` clear goes nowhere in the i-cache,
  `TAG` selects tag memory, otherwise code-word memory. Only address bits
  11-2 (or 11-4 for tags) select the entry.
- Isolated loads read the model, never the bus or scratchpad, never fault, and
  apply the normal byte/halfword extraction and sign extension.
- Isolated stores write the model with the whole register value, so halfword
  and byte stores behave as documented.
- Tag reads return the valid bits in `[3:0]` and the match result in bit 4.
- Route isolated accesses in the JIT to the checked helper instead of the
  direct fast-memory load/store, and drop the now-redundant store-only skip.
- Clear the model on reset.

## Non-goals

- i-cache refill, IBLKSZ burst length, line valid-bit timing, and scratchpad
  data-cache aliasing.
- The console-specific `0001E988h` isolated-load AND behavior; the emulator
  returns the plain code word.
- Emulating the `RAM=1, DS=0` scratchpad hang.
