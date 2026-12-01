#pragma once

#include "base.h"
#include "spu.h"

// Host window and presenter. SDL is confined to frontend_sdl.cpp; this header
// includes only core headers so no psx_base source can depend on the platform
// layer.
struct Frontend;
struct Gpu;

// Creates the window and streaming texture. Prints the SDL error and returns
// null if initialization fails. The window exists before a machine does, so it
// starts sized against the default 320x240 base image and adopts the machine's
// display area when `frontend_set_gpu` is called. `title` is the game title
// shown after the `psx | ` prefix (or no suffix when empty). When `sink` is
// supplied it is filled in with a 44.1 kHz stereo audio destination once the
// window exists. Everything the frontend owns is allocated from `arena`, which
// must outlive the frontend value.
Frontend* frontend_create(Arena* arena, u32 scale, Str title, SpuAudioSink* sink);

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

// Attaches the machine's GPU for frame capture. `gpu` must stay valid until the
// next call; the frontend only reads it, from the worker thread.
void frontend_set_gpu(Frontend* frontend, Gpu const* gpu);

// Sets the window title to `psx` or `psx | <title>`.
void frontend_set_title(Frontend* frontend, Str title);

// Stops or resumes the audio device without closing it. Pausing keeps the
// queued cushion so the next resume starts without an underrun.
void frontend_audio_pause(Frontend* frontend);
void frontend_audio_resume(Frontend* frontend);

// Drops the last presented picture so the next frame starts from a blank
// window. Used when the game returns to the launcher.
void frontend_clear_content(Frontend* frontend);

// Resizes the window to `scale` whole multiples of the current base image.
// Scale 0 picks the largest multiple that fits the desktop.
void frontend_set_scale(Frontend* frontend, u32 scale);

// Toggles the window between fullscreen and windowed.
void frontend_set_fullscreen(Frontend* frontend, bool enabled);

// Sets the output gain from a percentage (0-100).
void frontend_set_volume(Frontend* frontend, u32 volume);

// One entry of a host file dialog's filter list. `pattern` is a semicolon
// separated extension list without dots or wildcards, for example
// "cue;iso;bin", or "*" for every file.
struct FrontendFileFilter {
    char const* name;
    char const* pattern;
};

// Shows the host's open-file dialog. `on_file` runs on the main thread with an
// absolute path when the user confirms, and with an empty path on cancel or
// failure.
void frontend_open_file_dialog(Frontend* frontend, FrontendFileFilter const* filters,
                               u32 filter_count, void (*on_file)(void*, Str path), void* ctx);

// Registers a handler for files dropped on the window. `on_drop` runs on the
// main thread with the dropped path.
void frontend_set_drop_handler(Frontend* frontend, void (*on_drop)(void*, Str path), void* ctx);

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

// Supplies the shell drawing callback. It runs once per presented frame, after
// the game picture and outside the integer-scaled logical presentation, so the
// interface is never scaled with the picture. `draw` may be null.
void frontend_set_ui(Frontend* frontend, void (*draw)(void* ctx), void* ctx);
