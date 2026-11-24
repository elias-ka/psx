#pragma once

#include "base.h"
#include "spu.h"

// Host window and presenter. SDL is confined to frontend_sdl.cpp; this header
// includes only core headers so no psx2_base source can depend on the platform
// layer.
struct Frontend;
struct Gpu;

// Creates the window and streaming texture. Prints the SDL error and returns
// null if initialization fails. `gpu` must stay valid for the frontend's
// lifetime; the frontend only reads it. When `sink` is supplied it is filled in
// with a 44.1 kHz stereo audio destination once the window exists.
Frontend* frontend_create(Arena* arena, Gpu const* gpu, u32 scale, SpuAudioSink* sink);

void frontend_destroy(Frontend* frontend);

// Pumps the event queue. Returns false when the window should close.
bool frontend_pump(Frontend* frontend);

// Converts the active display rectangle to RGBA and presents it. Does nothing
// while the window is minimized.
void frontend_present(Frontend* frontend);

// Monotonic host time in nanoseconds. Used to anchor a field deadline before
// the emulated field runs.
u64 frontend_now_ns();

// Active-low controller button halfword from the current keyboard state.
// Returns PAD_BUTTONS_RELEASED when nothing is held.
u16 frontend_pad_buttons(Frontend* frontend);

// Sleeps until the given host deadline. Returns immediately when the deadline
// has already passed, so a slow presentation does not accumulate sleep debt.
void frontend_pace(u64 deadline_ns);

// Frames the SPU should generate before the next field to keep the device queue
// at its target. Returns 0 when no device is open.
u32 frontend_audio_wanted(Frontend* frontend);

// Enables the queue-health summary printed when the frontend closes.
void frontend_audio_stats_enable(Frontend* frontend, bool enabled);
