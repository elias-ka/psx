# The launcher and `slopstation.ini`

`slopstation` is the windowed application. Started without arguments it always opens
the launcher: BIOS, disc, and executable rows, a recent-media list, and Boot.
Paths remembered in `slopstation.ini` pre-fill those rows but never boot on their own.
Started with `--cd` or `--exe` it boots straight away and the menu bar drives
the running game. `slopstation_cli` is the headless emulator; it never reads or writes
the settings file.

Disc and executable are alternative boot sources in the launcher: selecting
one clears the other, because a host PS-EXE sideloads at the BIOS hook and
overrides the disc boot, so only one of them can be what Boot starts. Each
populated row also has a red X button that detaches the medium back to
`(none)`; removals are remembered like selections. Giving both `--cd` and
`--exe` on the command line still boots the executable with the disc mounted
for its CD reads, and either can then be removed after returning to the
launcher.

## Settings file

The application stores its settings in `slopstation.ini` next to `slopstation.exe` (or the
binary on Linux). The file is written atomically through `slopstation.ini.tmp` whenever
a setting changes, and is created on the first change.

Precedence is: built-in defaults, then `slopstation.ini`, then explicit command-line
options. A one-off flag is not written back; only values changed in the menus,
and media chosen in the launcher or by drag and drop, are stored.

A missing file is fine. A key with an unparseable value keeps its default and
appears as a warning in the launcher. Unknown sections and keys are ignored.

Relative paths are resolved against the working directory, exactly like the
command line. The file dialogs store absolute paths.

### Format

```ini
[paths]
bios = roms/SCPH1001.BIN
disc =
exe  =

[recent]
0 = roms/tests/bin/cpu/cop.exe

[video]
scale      = 0
fullscreen = 0
bilinear   = 0
stats      = 0

[audio]
enabled = 1
volume  = 100

[emulation]
region  = auto
jit     = auto
fastmem = auto
cache   = 1

[cards]
card0 =
card1 =
```

| Section | Key | Values |
| --- | --- | --- |
| `[paths]` | `bios`, `disc`, `exe` | file paths, empty for none |
| `[recent]` | `0` .. `7` | newest first |
| `[video]` | `scale` | `0` = fit the desktop, `1` .. `8` = whole multiples (default `2`) |
| | `fullscreen` | `0` or `1` |
| | `bilinear` | `0` or `1` |
| | `stats` | `0` or `1`, frame rate in the window title |
| `[audio]` | `enabled` | `0` or `1` |
| | `volume` | `0` .. `100` percent |
| `[emulation]` | `region` | `auto`, `america`, `europe`, `japan` |
| | `jit` | `off`, `on`, `auto` |
| | `fastmem` | `off`, `on`, `auto` |
| | `cache` | `0` or `1`, block cache |
| `[cards]` | `card0`, `card1` | 128 KiB memory-card images |

`0`/`1`, `true`/`false`, and `on`/`off` are accepted for every boolean.

## What applies when

Video and audio changes take effect immediately: scale, fullscreen, bilinear
filtering, the title stats readout, and volume. Emulation settings and the
memory-card slots are marked **restart required** while a game runs; they are
saved at once and applied at the next boot.

## Drag and drop

Dropping a file on the window routes it by kind:

| Dropped file | Treated as |
| --- | --- |
| `.cue`, `.iso` | disc image |
| `.bin` of exactly 512 KiB | BIOS |
| any other `.bin` | raw disc image |
| `.exe` | PS-EXE |

In the launcher the file fills the matching row; the game still waits for
Boot. While a game runs, a disc or executable replaces the running game,
starting from power-on with the new media's title. Any other file is reported
in the launcher and changes nothing.

## Menu commands

The `SlopStation` menu in the launcher offers Open Disc, Open Executable, Select BIOS,
Recent, Boot, and Quit. While a game runs it offers Pause (or Resume), Reset,
Open Disc, Return to Launcher, and Quit. Reset restarts the same media from
power-on; Return to Launcher writes the memory cards and shows the launcher
again.

