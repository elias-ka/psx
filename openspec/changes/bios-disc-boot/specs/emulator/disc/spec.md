# Spec Delta

## REMOVED Requirements

### Requirement: The boot executable is read from the ISO9660 volume

**Reason**: A BIOS disc boot lets the guest shell resolve `SYSTEM.CNF` and read
the boot executable through the emulated CD-ROM. The host no longer needs to
parse the ISO9660 volume to start a disc game.

**Migration**: Supply a BIOS with the disc. Omit `--exe`; the BIOS shell loads
the disc executable. Use `--exe` only when a host executable should override
the disc.
