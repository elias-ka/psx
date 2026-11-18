# Design

## Context

See `proposal.md` - Why. Today `0x1F801000..0x1F801FFF` is served by
`machine_io_read/write`: timers are special-cased at `0x100`, everything else is
stored in `io_regs[0x1000]`. SIO0 therefore exists as bytes, not as a device.

Two existing conventions constrain the implementation:

- `dispatch_write` (`src/v2/bus.cpp:219`) sends every on-die store to
  `region->write(ctx, offset, value << ((paddr & 3) * 8), 4)`. The original
  access width is discarded; a handler must recover the lane from the address.
  Reads arrive with their real width and address.
- `machine_step` advances GPU, timers, and DMA by
  `MACHINE_CPU_CYCLES_PER_STEP` (3 cycles) before refreshing `CAUSE`.

`ps1_docs/sio/serialinterfacessio.md` and
`ps1_docs/sio/controllersandmemorycards/` define the registers and protocol.

## Goals / Non-Goals

**Goals:**

- Make the BIOS see a controller and a memory card in slot 1 and an empty slot 2.
- Keep transfer, `/ACK`, and interrupt timing in one place so the kernel's
  stale-interrupt acknowledge cannot swallow a request.
- Keep the pad state and the card image arena-owned and free of host types.

**Non-Goals:**

- SIO1 and anything behind the expansion port.
- Multitap, analog/DualShock modes, rumble, mice, lightguns.
- Bit-exact baud timing, TX/RX FIFO overflow, parity/framing errors.
- Memory card files, formatting UI, write protection.
- Cycle-accurate ACK-to-SCAN relationships inside a byte.

## Decisions

### Dispatch SIO0 inside the existing I/O region

`machine_io_read/write` already owns `0x1F801000..0x1F801FFF`; SIO0 at `0x40`
falls inside it. Intercepting there keeps one owner for the I/O hole and avoids
fighting `find_region` order with a second overlapping region.

Alternative considered: register a dedicated region at `0x1F801040`. Rejected
because `find_region` returns the first match, so the broad region would shadow
it unless registration order became load-bearing.

### Recover the on-die write lane in `sio0_write`

Because of the `dispatch_write` shift, `sio0_write` computes
`shift = (offset & 3) * 8`, shifts the value back down, and dispatches on
`offset & ~3`. A `sb` to DR and a `sw` to DR both arrive as a 4-byte write with
the byte in the low lane; both mean "send this byte". Reads shift the built
register word right by the same amount, like `interrupts_read`.

### Complete transfers at the firmware acknowledge, with a 1500-cycle fallback

DR writes start a transfer and `sio0_step(cycles)` normally completes it after
1500 cycles (~44 us at 33.8688 MHz, the documented IRQ7 latency). That delay is
only a fallback: the controller firmware writes a byte, acknowledges CTRL bit 4,
clears `I_STAT` bit 7, and then waits for the new request. Its polling loop is
short in this timing model (a handful of status reads), so a fixed 1500-cycle
response lands after the loop gives up.

To keep the handshake independent of the polling loop's speed,
`machine_interrupts_write` calls `sio0_complete_at_ack` whenever a write clears
`I_STAT` bit 7. The in-flight transfer completes there, and the controller
request is raised again after the acknowledge, so the firmware's subsequent wait
sees it. Software that does not acknowledge `I_STAT` first still gets the
1500-cycle response.

Alternative considered: shorten the fixed delay to the observed window. It works
for SCPH1001 but the window is only tens of cycles wide and would break with any
change to CPU or bus timing, so the acknowledge-relative completion is used
instead.

Alternative considered: track the baud timer and derive the byte time from
BR/MODE. Rejected: the kernel programs `BR=0088h` and never observes the timer,
and the fallback has the same outcome with less state.

### Model the port as a byte-in/byte-out pipeline

`Sio0` owns two `Sio0Port` entries. Each port has a `Pad` and a `MemoryCard`.
Every transfer carries one received byte in and one transmitted byte out;
devices advance a packet phase and decide whether to assert `/ACK` for the next
byte.

```
DR write B ------------------------------> transfer starts, /ACK released
                                          |
                 sio0_step counts 3 cycles per machine step
                                          |
                 t=1500: RX <- device.tx; device_handle_byte(B) -> tx, ack
                         ack ? STAT.7=1, STAT.9=1, I_STAT.7 : nothing
```

The address byte is special only because no device is selected yet: on `/CS`
assert both device phases reset, `tx` reads `FFh`, and the completed byte is
offered to both devices. At most one matches and becomes the active device for
the rest of the packet.

### /ACK is a level, the interrupt is sticky

`STAT.7` follows the device's `ack` flag, released when the next DR write
starts. `STAT.9` latches and clears only through CTRL bit 4 or a port reset, so
the kernel's acknowledge order is not observable. `I_STAT` bit 7 is raised on
the 0-to-1 edge when a transfer completes with `ack` set; acknowledging `I_STAT`
does not touch SIO0 state.

`/CS` deassert (CTRL bit 1) or a port-select change aborts the in-flight
transfer, releases `/ACK`, and resets every device phase in that port. Without
that, the next poll's `01h` would be consumed as a later packet byte.

### ACK every byte except the packet's last

The last byte must not request another, per the `DSR` description. Intermediate
bytes always ACK; that is compatible whether or not the kernel waits between the
address MSB and LSB. The memory card's documented ~31000-cycle extra delay is
not modeled: it is ~0.9 ms and would only matter to a cycle-accurate observer.

### Digital pad

`Pad` holds `u16 buttons` (0 = pressed), a phase, and the outgoing byte.
Address `01h` matches; command `42h` selects the standard poll; replies are
`41h`, `5Ah`, button low, button high; then no ACK. The host callback is sampled
once when the address byte is accepted so all four replies belong to one sample.

### Host input is a plain callback

`pad.h` defines the button bits and `using PadInputFn = u16 (*)(void* ctx)`.
`machine_create` takes a `MachineConfig` with the BIOS and an optional input
callback plus context, so construction-time wiring is explicit and later devices
can extend the struct. The core never sees SDL; the frontend owns scancode
mapping and calls `SDL_GetKeyboardState` when sampled.

The callback runs during BIOS boot before the window exists, so the frontend
returns "all released" until it is created. Test runners pass no callback and
therefore see a pad with every button released.

Alternative considered: a post-create `machine_set_pad_input`. Rejected because
it makes the initialized state differ from the constructed state for no gain.

### Memory card image

`MemoryCard` points at `0x20000` bytes from the persistent arena and holds the
protocol phase, command, sector address, byte index, flag, and checksum. The
formatted image is:

```
frame 0        "MC" + 7Dh zero + checksum (0Eh)
frames 1..15   state A0h, zeros, per-frame XOR checksum
frames 16..35  broken sector list, FFFFFFFFh entries, checksums
frames 36..55  FFh
frames 56..62  FFh
frame 63       copy of frame 0
```

Commands supported: `52h` read (flag, `5Ah`, `5Dh`, confirmed address, 128
bytes, checksum, `47h`), `57h` write (128 bytes + checksum, answers `5Ch`,
`5Dh`, `47h`/`4Eh`/`FFh`), `53h` ID (`5Ah 5Dh 5Ch 5Dh 04h 00h 00h 80h`). An
out-of-range sector answers `FFFFh` and aborts the read; an unsupported command
stops ACKing. The flag byte reads `08h` until the first successful write.

`machine_reset` resets the SIO0 registers and protocol but leaves the card
image intact, so a test reset does not wipe a save.

Alternative considered: store the card as a file. Rejected for this change: the
observable goal is the BIOS shell listing a formatted card, and file persistence
brings path, format, and flush concerns that do not belong here.

## Data layout

```
struct Pad {
    u16 buttons;   // 0 = pressed
    u8 phase;
    u8 tx;
    bool ack;
    bool present;
};

struct MemoryCard {
    u8* sectors;   // 0x20000 from the persistent arena, or null
    u8 flag;
    u8 command;
    u8 phase;
    u16 address;
    u16 index;
    u8 checksum;
    u8 end;        // write result byte: 47h, 4Eh, or FFh
    u8 buffer[MEMORY_CARD_SECTOR_SIZE]; // staged write data
    u8 tx;
    bool ack;
};

struct Sio0Port { Pad pad; MemoryCard card; };

struct Sio0 {
    u16 mode, control, baud;
    bool irq;          // STAT.9
    bool ack_level;    // STAT.7
    bool rx_ready;
    u8 rx;
    u8 pending_tx;
    u32 transfer_cycles;
    bool transfer_active;
    PadInputFn pad_input;
    void* pad_input_ctx;
    Sio0Port ports[2];
};
```

`Machine` embeds `Sio0` by value; the card's 128 KiB is a separate arena
allocation made in `machine_create`. No device allocates while the machine runs.

## Risks / Trade-offs

- **1500 cycles is wrong for some BIOS revision** -> the fallback is only used
  by software that does not acknowledge `I_STAT` first; the controller firmware
  path completes at its acknowledge and does not depend on the constant.
- **Forced completion at the acknowledge is earlier than the baud time** -> the
  firmware reads the byte after the acknowledge, so it sees valid data; only
  cycle-accurate observers can tell. Record the approximation.
- **Skipped 31k-cycle card delay** -> the kernel waits for `/ACK`, not for a
  fixed cycle count, so answering early is safe; only cycle observers can tell.
- **Single-slot RX latch instead of an 8-byte FIFO** -> 16/32-bit DR reads lose
  the preview bytes. The kernel transfers one byte per ACK, so this is not
  observable in normal use; record it if a ROM relies on FIFO reads.
- **Baud timer reads zero in STAT bits 11-31** -> the kernel does not poll it;
  revisit if a game does.
- **Card format details may differ from a retail formatted card** -> verify the
  shell reports 15 free blocks; adjust frames 16..63 if the manager disagrees.
- **Pad polling adds work to every VBlank** -> a few hundred instructions per
  frame; rerun `psx2_test_cpu` and `psx2_test_peterlemon` to confirm the boot
  budget still reaches the sideload hook.
- **Present-by-default pad in headless runs** -> the firmware now sees a
  controller with no buttons; existing CPU/GPU tests only observe TTY output,
  but rerun the suite to confirm.
- **Windowed shell verification** -> the windowed boot stalls at the SCE logo in
  this environment, so the controller path is validated end-to-end with the
  JaCzekanski `input/pad/pad.exe` ROM (its TTY output reports a real press). The
  card manager view remains a manual check once the shell reaches its menu; the
  card protocol itself is covered by `psx2_test`.

## Migration Plan

No stored data or external protocol changes. `machine_create` takes a
`MachineConfig`; the CPU, PeterLemon, and GPU runners pass an empty config, and
`main.cpp` passes the pad callback. Rollback is removing the SIO0 interception,
which returns the registers to plain `io_regs` storage.

## Open Questions

None blocking. Memory card file persistence and analog controllers are
deliberately deferred follow-ups.
