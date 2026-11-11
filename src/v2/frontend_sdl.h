#pragma once

#include "base.h"

// Host window and presenter. SDL is confined to frontend_sdl.cpp; this header
// includes only base.h so no psx2_base source can depend on the platform layer.
struct Frontend;

// Creates the window and streaming texture. Prints the SDL error and returns
// null if initialization fails. `vram` must stay valid for the frontend's
// lifetime; the frontend only reads it.
Frontend* frontend_create(Arena* arena, u16 const* vram, u32 scale);

void frontend_destroy(Frontend* frontend);

// Pumps the event queue. Returns false when the window should close.
bool frontend_pump(Frontend* frontend);

// Converts the whole VRAM to RGBA and presents it. Does nothing while the
// window is minimized.
void frontend_present(Frontend* frontend);
