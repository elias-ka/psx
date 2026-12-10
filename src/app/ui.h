#pragma once

#include "base.h"
#include "options.h"
#include "settings.h"

// Shell state, owned by main.cpp and shown by the UI.
enum class AppState {
    Launcher,
    Running,
    Paused,
};

// The media the next boot will use. All views are arena-owned and may be empty.
struct UiMedia {
    Str bios;
    Str disc;
    Str exe;
    Str status; // last failure or warning, empty when there is nothing to say
};

// Everything the shell reads and edits. `options` and `recent` are mutated in
// place; main.cpp saves and applies the result when `settings_changed` is set.
struct UiModel {
    AppState state;
    UiMedia media;
    Options* options;
    RecentMedia* recent;
    bool settings_locked; // a machine is running: boot-time settings wait
};

// What the shell asked for this frame. main.cpp clears the struct and then
// performs every set command.
struct UiCommand {
    bool quit = false;
    bool boot = false;
    bool pause = false;
    bool resume = false;
    bool reset = false;
    bool return_to_launcher = false;
    bool open_bios = false;
    bool open_disc = false;
    bool open_exe = false;
    bool remove_bios = false;
    bool remove_disc = false;
    bool remove_exe = false;
    bool open_card0 = false;
    bool open_card1 = false;
    s32 open_recent = -1;
    bool settings_changed = false;
    s32 window_scale_request = -1; // one-shot resize: 0 = fit desktop, 1..8 = whole multiples
};

struct Ui;

Ui* ui_create(Arena* arena);
void ui_destroy(Ui* ui);

// Applies the shell's dark-grey theme and rounding. Call once after the ImGui
// context exists and before the first frame.
void ui_apply_style();

// Loads the interface and monospace fonts and scales the style for the monitor.
// Call once after ui_apply_style(). `arena` only needs to outlive the call.
void ui_load_fonts(Arena* arena, f32 scale);

// Draws one frame: the menu bar in every state and the launcher when no game
// is running. Called between ImGui::NewFrame and ImGui::Render.
void ui_frame(Ui* ui, UiModel const& model, UiCommand* command);
