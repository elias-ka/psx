# emulator/bus Spec Delta

## ADDED Requirements

### Requirement: The BIOS window follows the DEV2 size field

`DEV2`'s Delay/Size register (`1F801010h`) bits 16 through 20 SHALL select the
BIOS window as `1 << N` bytes. N=19 SHALL expose only the 512 KiB image, and
N=22 SHALL repeat that image through `1FC00000h..1FFFFFFFh`. The field SHALL
read back the written value.

#### Scenario: Last 4 MiB mirrors the ROM

- **WHEN** software writes size field 22 to `1F801010h` and reads
  `1FF00000h`
- **THEN** the read returns the same byte as `1FC00000h`

#### Scenario: 512 KiB window removes the mirror

- **WHEN** software writes size field 19 to `1F801010h` and reads `1FF00000h`
- **THEN** the bus reports a bus error

#### Scenario: The size field reads back

- **WHEN** software writes and reads `1F801010h`
- **THEN** the size field returns the written value

### Requirement: Memory-control registers reset to their boot values

On reset the machine SHALL seed the documented memory-control values:
`DEV0_ADDR=1F000000h`, `DEV8_ADDR=1F802000h`, Delay/Size `0013243Fh`,
`00003022h`, `0013243Fh`, `200931E1h`, `00020843h`, and `00070777h` at
`1F801008h..1F80101Ch`, `COM_DELAY=00031125h`, and `DRAM_CTRL=00000B88h`.

#### Scenario: Values after reset

- **WHEN** a machine is created and software reads the memory-control registers
- **THEN** `1F801000h` is `1F000000h`, `1F801004h` is `1F802000h`,
  `1F801010h` is `0013243Fh`, `1F801020h` is `00031125h`, and `1F801060h` is
  `00000B88h`

#### Scenario: Software still overrides the seed

- **WHEN** software writes a different value to a memory-control register
- **THEN** the readback returns the written value

### Requirement: Delay/Size bit 30 reads zero

Each Delay/Size register at `1F801008h..1F80101Ch` SHALL read bit 30 as zero
after any write, and SHALL return every other written bit.

#### Scenario: Bit 30 is masked

- **WHEN** software writes `FFFFFFFFh` to a Delay/Size register and reads it
- **THEN** bit 30 reads zero and the other bits read one

### Requirement: Locked I/O ranges report bus errors

Accesses to the documented locked ranges inside the I/O block SHALL report a bus
error instead of reading fabricated data or silently discarding a store. The
ranges are `1F801024h..1F80103Fh`, `1F801064h..1F80106Fh`,
`1F801078h..1F80107Fh`, `1F801140h..1F8017FFh`, `1F801804h..1F80180Fh`,
`1F801818h..1F80181Fh`, and `1F801828h..1F801BFFh`.

#### Scenario: Read from a locked gap

- **WHEN** the CPU reads `1F801140h`
- **THEN** the bus reports a bus error

#### Scenario: Write to a locked gap

- **WHEN** the CPU writes `1F801078h`
- **THEN** the bus reports a bus error

#### Scenario: Neighbouring registers still work

- **WHEN** software accesses `1F801070h` and `1F801100h`
- **THEN** the interrupt and timer registers behave normally

#### Scenario: Ignored DMA registers

- **WHEN** software accesses `1F8010F8h..1F8010FFh`
- **THEN** the access is ignored without a bus error, as the documentation
  describes
