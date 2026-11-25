# Design

## Outcome

The PAL fault comes from the ROM image, not from the emulator. `roms/SCPH5502.BIN`
is the known-bad SCPH-5502 dump:

| Image | MD5 | CRC32 | Status |
| --- | --- | --- | --- |
| `roms/SCPH5502.BIN` | `e56ec1b027e2fe8a49217d9678f7f6bb` | `4d9e7c86` | bad dump, TOSEC `ps-30e [b]` |
| Genuine SCPH-5502 | `32736f17079d0b2b7024407c39bd3050` | `d786f0b9` | reference image |

TOSEC records the bad image as
`Sony PlayStation SCPH-5502 & SCPH-5552 BIOS v3.0 (1997-01-06)(Sony)[b].bin`, and
`psx-bios-package` lists `e56ec1b0...` in its `CORRUPT_ROMS` map against the
reference hash.

The boot half of the bad image is intact, which is why it prints
`PS-X Realtime Kernel Ver.2.5` and `KERNEL SETUP!` and performs the shell copy.
The shell half is overwritten with unrelated 16-bit DOS code, so the first shell
call lands in that garbage, raises a reserved instruction, and reaches the A0(40h)
self-jump.

No emulator change is required: the CPU executes exactly what the ROM supplies,
and the EPC/`CAUSE` values were already correct.

Evidence is recorded in `verification.md`. A genuine PAL BIOS (`SCPH-102B.BIN`,
MD5 `de93caec13d1a141a40a79f5c86168d6`) boots the shell, reads `SYSTEM.CNF`,
loads `SLES_000.49`, and starts Rayman, so the PAL path itself is sound.

## What the boot actually does

- The boot code at `0xBFC06FF0` copies the shell image with `jal 0xBFC02B50`
  (`memcpy`, byte `lbu`/`sb` loop): destination `0x80030000`, source
  `0xBFC18000`, length `0x67FF0` (`lui`/`ori` immediates at `0xBFC06FFC`..
  `0xBFC07010`).
- The copy is a plain linear image, which is why
  `0x800468FD..0x80098000` equals `0xBFC2E8FD..0xBFC7FFF0` byte for byte. The
  earlier "333 KiB at `0xBFC2E8FD`" observation is the tail of this one copy, not
  a separate relocation with a different base; the delta is `0x80018000` in both
  cases.
- After the copy the boot code flushes the cache (`0xBFC01920` mirrored-entry
  trick, `0xFFFE0130` cache control `0x1E988`) and calls `0x80030000` with
  `jalr` at `0xBFC07024`.
- The shell stub calls its kernel entries. In `SCPH5502.BIN` that is
  `jal 0x8005A2F0` at `0x80030008`; the same stub calls `0x80068D00` in
  `SCPH-102B.BIN` and `0x8005A8D0` in `SCPH1001.BIN`, and both of those land in
  MIPS code.

## Corrupt region

`0x8005A2F0` maps to ROM `0xBFC422F0`. That ROM offset holds 16-bit x86 code
(`89 46 FC`, `83 3E DE 53 00`, `CD 2F`, `C8/ENTER`, `C9/LEAVE`, `CB/RETF`, far
calls), not MIPS. Measuring the fraction of words with a plausible MIPS opcode
per 4 KiB shows the damage:

- Boot region `0x0..0x18000`: about 99% plausible.
- Shell image `0x18000..0x40000`: about 99% plausible.
- Shell image `0x40000..0x80000`: about 12-70% plausible, i.e. overwritten.

So the dump is a partially corrupted image, not a revision difference.

## Decisions

### Treat the fault as data, not as a CPU defect

The faulting word `0x0053DE3E` at `0x8005A2F4` is an undefined SPECIAL function.
The preceding word at `0x8005A2F0` is a valid `lb`, so the PC genuinely falls
through into the garbage. `CAUSE=0x28` (RI) and `EPC=0x8005A2F4` describe the
executed instruction correctly.

Alternative: change exception entry so EPC names a caller or return address.
Rejected - it would hide the real fault and contradicts the CPU spec.

### Compare against a genuine same-region BIOS

`SCPH-102B.BIN` (PAL, System ROM 4.5) is used as the working reference. It boots,
reaches the shell, and starts Rayman, which shows the PAL boot path and the shell
copy are implemented correctly.

Alternative: patch the bad image or special-case its hash. Rejected - the
emulator must not patch ROM or BIOS memory.

### Keep the follow-on bug separate

With a genuine PAL BIOS, Rayman reaches the game and then prints the existing
`VSync: timeout` loop. That is the already-captured
`fix-vblank-event-dispatch` / `fix-card-pad-init` work, not a PAL BIOS issue, and
is not changed here.

## Risks / Trade-offs

- **Bad dump is the only copy available** -> The PAL end-to-end gate cannot pass
  until a reference `32736f17...` image is supplied. The change records the
  evidence so the failure is not mistaken for an emulator defect.
- **Hash checks are host-side** -> Do not add the corruption evidence to the
  emulator core or to per-access paths.
- **Region behaviour differs between 5502 and 102B** -> Verify with `SCPH-102B`
  rather than assuming the shell layout matches `SCPH1001`.

## Open Questions

None for this change. Rayman's `VSync: timeout` under a genuine PAL BIOS is
tracked by `fix-vblank-event-dispatch`.
