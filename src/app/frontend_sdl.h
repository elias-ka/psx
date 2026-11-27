#pragma once

#include "base.h"
#include "spu.h"

// Host window and presenter. SDL is confined to frontend_sdl.cpp; this header
// includes only core headers so no psx_base source can depend on the platform
// layer.
struct Frontend;
struct Gpu;

// Creates the window and streaming texture. Prints the SDL error and returns
// null if initialization fails. `gpu` must stay valid for the frontend's
// lifetime; the frontend only reads it. `title` is the game title shown after
// the `psx | ` prefix (or no suffix when empty). When `sink` is supplied it is
// filled in with a 44.1 kHz stereo audio destination once the window exists.
Frontend* frontend_create(Arena* arena, Gpu const* gpu, u32 scale, Str title, SpuAudioSink* sink);

void frontend_destroy(Frontend* frontend);

// Emulation worker. The worker owns the machine, audio output, and frame
// capture; the main thread owns the window, events, and presentation.
using FrontendWorkerFn = int (*)(void*);

// Starts the worker and marks the frontend running. Returns false if the thread
// could not be created.
bool frontend_start_worker(Frontend* frontend, FrontendWorkerFn fn, void* data);

// Clears the run flag and joins the worker. Bounded by one field period.
void frontend_stop_worker(Frontend* frontend);

bool frontend_running(Frontend* frontend);
bool frontend_failed(Frontend* frontend);

// Marks the session failed and wakes the main thread so it can stop.
void frontend_fail(Frontend* frontend);

// Worker-side: converts the current display rectangle and publishes it for the
// main thread. Reads the GPU, so it must run on the machine's thread.
void frontend_capture(Frontend* frontend);

// Main-thread: waits for and drains events, updates the controller snapshot.
// Returns false when the window should close.
bool frontend_wait(Frontend* frontend);

// Main-thread: uploads and presents the newest published frame. Returns false
// when no frame is pending or the window is minimized.
bool frontend_present(Frontend* frontend);

// Monotonic host time in nanoseconds. Used to anchor a field deadline before
// the emulated field runs.
u64 frontend_now_ns();

// Active-low controller button halfword from the current keyboard state.
// Returns PAD_BUTTONS_RELEASED when nothing is held.
u16 frontend_pad_buttons(Frontend* frontend);

// Latest sampled controller state, safe to read from the worker thread.
u16 frontend_pad_state(Frontend* frontend);

// Sleeps until the given host deadline. Returns immediately when the deadline
// has already passed, so a slow presentation does not accumulate sleep debt.
void frontend_pace(u64 deadline_ns);

// Frames the SPU should generate before the next field to keep the device queue
// at its target. Returns 0 when no device is open.
u32 frontend_audio_wanted(Frontend* frontend);

// Enables the queue-health summary printed when the frontend closes.
void frontend_audio_stats_enable(Frontend* frontend, bool enabled);

// Shows the frame rate, per-frame time, and audio queue depth in the window
// title. Off by default; the readout is a diagnostic, not a normal HUD.
void frontend_stats_enable(Frontend* frontend, bool enabled);
