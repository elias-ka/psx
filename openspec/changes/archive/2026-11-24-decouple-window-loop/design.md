# Design

## Context

See `proposal.md` for motivation. Current state that shapes the approach:

- The windowed loop in [main.cpp](../../../src/v2/main.cpp) runs the BIOS boot
  and one emulated field per iteration, then calls `frontend_present` and
  `frontend_pace`. Audio is produced at the top of the same loop by the host
  clock, so presentation, event handling, and audio production share one thread.
- `frontend_present` reads the GPU, converts the display rectangle to RGBA, and
  uploads it to the texture in one call
  ([frontend_sdl.cpp](../../../src/v2/frontend_sdl.cpp)). The GPU must therefore
  stay on whichever thread presents.
- Controller reads enter the machine through `host_pad_buttons`, which calls
  `frontend_pad_buttons` and `SDL_GetKeyboardState` during emulation.
- SDL window, renderer, and texture operations belong on the main thread.
  SDL audio stream calls are thread-safe.
- There is no threading anywhere in v2 today; all state is plain fields on
  arena-owned structs.

## Goals / Non-Goals

**Goals:**

- A blocked or modal main-thread loop cannot stop emulation or audio.
- Only finished frames and a controller snapshot cross the thread boundary.
- The main thread still owns every SDL window, renderer, and texture call.
- The core stays single-threaded, arena-owned, and deterministic in headless
  runs.

**Non-Goals:**

- Animating the picture inside a native move loop. Accepted behavior is the last
  frame during the drag and the live frame on release.
- Custom window chrome or platform window-procedure hooks.
- Locks, atomics, or threads inside the emulator, bus, SPU, or GPU.
- Changing the audio clock, the queue target, or the field pacer.
- Pausing emulation when the window loses focus or is minimized.

## Decisions

### Thread boundary: machine and audio on the worker; window on the main thread

The worker owns the machine, the host audio clock, the GPU-to-RGBA conversion,
and the windowless side effects (TTY, sideload, tag and GPU trace dumps). The
main thread owns the window, renderer, texture, event pump, and presentation.

Alternative considered: make the SDL audio callback the SPU producer. That keeps
one emulation thread and fixes audio, but it puts the SPU state on the audio
thread while DMA and register writes remain on the emulation thread. It would
need locks or a command queue inside the core, undo the single-threaded host
clock, and still leave the window frozen during a drag. Rejected.

Alternative considered: a custom borderless drag or a Windows window-procedure
subclass so the picture keeps updating. Both reimplement window behavior or
depend on one platform. The accepted drag behavior does not justify them.

### One shared frame, copied under a mutex

The worker converts the field into its private `rgba` buffer exactly as
`frontend_present` does today, then takes a mutex and copies the rectangle into a
shared frame buffer with its width and height, and sets `has_frame`. The main
thread takes the mutex, uploads the shared buffer into the texture, clears
`has_frame`, and releases it. The mutex is held only for a ~300 KB copy or the
texture upload, never for the conversion.

Alternative considered: three rotating slots with an atomic published index.
Faster in theory, but it needs a rule for the slot the presenter may still be
reading and a policy for lapping. For one 320x240-to-640x480 rectangle per
16 ms, the copy is under 0.1 ms. Correctness is worth more than the copy.

The worker waits at most one upload (~0.5 ms) if the presenter is mid-copy.
During a drag the presenter is not copying at all, so the worker never waits.

### The main thread waits on events, not on the field deadline

The worker keeps `frontend_pace(frame_start + field_duration)`, so emulated time
still advances at the field rate. The main thread blocks in `SDL_WaitEvent`,
handles quit, resize, and focus events, and presents when a user event says a
frame is ready. Vsync paces the presenter; a slow display drops frames instead
of delaying the worker.

The worker pushes one coalesced user event per published frame: an atomic
`frame_event_pending` keeps it to one event in flight. If the main thread is
inside a move loop, events queue in SDL; on return it drains them, clears the
flag, and presents the newest frame once.

Alternative considered: keep the main thread on a 60 Hz present loop. It works
but wakes the process 60 times a second even when no frame is ready and adds up
to a field of latency. Event-driven is simpler and idle-friendly.

### Input is sampled on the main thread and published atomically

`frontend_pump` already runs `SDL_PollEvent`. After each pump, the main thread
converts the keyboard state with `frontend_pad_buttons` and stores the result in
an atomic `u16`. `host_pad_buttons` reads that atomic. The worker never calls
`SDL_GetKeyboardState`.

During a native move loop the main thread is not pumping, so the worker keeps
using the last snapshot. Keys pressed mid-drag apply after release; that is the
OS loop's behavior, not a new limitation.

### Display-area changes travel with the frame

The worker snapshots the display area and the converted rectangle together.
When the main thread sees a different width or height, it updates the logical
presentation and the window minimum size before uploading. The main thread never
calls `gpu_display_area` or reads VRAM.

### Lifecycle: stop, join, destroy

`Frontend` gains `running` and `failed` atomics. The worker checks `running`
between fields (a field is at most ~17 ms), which bounds shutdown. The main
thread sets `running = false`, pushes a wake event, and joins before calling
`frontend_audio_close`, destroying the window, or calling `SDL_Quit`. A failed
sideload sets `failed`, pushes the event, and returns; the main loop notices and
exits with failure after the join.

Alternative considered: `SDL_KillThread` or abandoning the thread at exit.
Neither is safe with the audio stream and arena ownership.

## Data Layout and Lifetime

All new state is on the existing arena-owned `Frontend` and `HostInput`:

- `frame`: shared RGBA buffer, `GPU_VRAM_PIXELS` pixels, allocated from the
  persistent arena next to the existing `rgba`. Two buffers of ~2 MB each fit
  comfortably in the 64 MB arena.
- `frame_width`, `frame_height`: guarded by the same mutex as `frame`.
- `SDL_Mutex* frame_mutex`, `SDL_Thread* worker`: created and destroyed by the
  frontend, not by the arena; they are OS handles, not emulated state.
- `SDL_AtomicInt has_frame`, `frame_event_pending`, `running`, `failed`; and
  `SDL_AtomicInt pad_buttons` (stored as an int, used as a `u16`).
- The worker owns `machine`, `sink`, the audio stats, and its private `rgba`.
  The main thread owns `window`, `renderer`, `texture`, and input sampling.

No heap allocation joins the hot path. The mutex and thread handles are created
once in `frontend_create` and released in `frontend_destroy`.

## Timing and Accuracy

- Emulated field cadence stays on the worker and is unchanged.
- Audio production is unchanged: the worker tops the device queue up to the
  three-field target at the top of each field.
- Presentation gains at most one field of latency because the worker finishes a
  frame before publishing it. During a drag the picture is the last completed
  frame; on release it is the newest one.
- Headless runs never create the worker, so WAV captures and machine timing are
  byte-for-byte unchanged.
- No hardware behavior changes, so no `ps1_docs` reference is added.

## Risks / Trade-offs

- **Frame copy adds a shared-resource stall.** → The copy is small and the lock
  is never held during conversion; if profiling shows contention, move to a
  three-slot published ring.
- **A missed wake event stalls presentation.** → `has_frame` is the source of
  truth; the main thread also presents after handling any event if a frame is
  pending, so a lost user event cannot freeze the picture.
- **Shutdown races with SDL teardown.** → Join before any destroy or `SDL_Quit`,
  and check `running` between fields so the join is bounded.
- **Input is stale during a drag.** → Accepted; it is the last snapshot and
  applies on release.
- **The worker keeps using CPU during a drag.** → Required: the emulator must
  keep running, and audio must keep filling.
- **Debug output from the worker interleaves with main-thread errors.** → Only
  the worker writes TTY and trace output; the main thread writes failures.
  Interleaving is cosmetic.
- **The picture freezes during a native drag.** → Documented and accepted; it
  is the only behavior available without replacing the native window chrome.

## Migration Plan

1. Split `frontend_present` into a capture step and a present step, keeping the
   current single-threaded loop. Confirm the picture is unchanged.
2. Add the shared frame, mutex, atomics, and input snapshot in the same
   single-threaded loop. Confirm the picture and input still work.
3. Move the windowed loop to the worker and replace the main loop with
   pump/present. Confirm boot, PlaySong, and drag behavior.
4. Add stop/join/failure handling and verify close during a drag.
5. Run the full suite and the WAV hash comparison. Rollback is one commit: the
   worker path and the handoff are additive, and the headless path never uses
   them.

## Open Questions

None that change the approach. Whether to skip capture while minimized is a
later optimization; audio must keep running either way, and capture costs about
a millisecond per field.
