#pragma once

#include "base.h"

// A per-machine guest-address window. `base + guest_offset` is the host address
// of a guest virtual address; the backing object is shared by every view so
// RAM, BIOS, and the scratchpad aliases observe the same bytes. The platform
// implementation returns null when the host cannot provide an exact 4 KiB
// mapping, in which case the caller keeps the checked bus path.
enum class GuestWindowAccess : u8 {
    None,
    Read,
    ReadWrite,
};

struct GuestWindowView {
    u32 guest_offset;
    iz size;
    GuestWindowAccess access;
};

enum : u32 {
    GUEST_WINDOW_MAX_VIEWS = 96,
};

struct GuestWindow {
    u8* base;
    iz size;
    iz backing_size;
    void* backing; // section handle (Win32) or file descriptor (POSIX)
    u32 view_count;
    GuestWindowView views[GUEST_WINDOW_MAX_VIEWS];
};

GuestWindow* guest_window_create(Arena* arena, iz reserve_size, iz backing_size);
void guest_window_destroy(GuestWindow* window);

// Number of live windows in this process. Used by the machine lifetime test.
u32 guest_window_live_count();

// Maps `size` bytes of the backing object at `backing_offset` to
// `base + guest_offset`. Offsets and sizes are page-aligned.
bool guest_window_map(GuestWindow* window, iz backing_offset, u32 guest_offset, iz size,
                      bool writable);

// Changes the protection of an already mapped view and records the new access
// level. Guest ranges outside the current mirror stay mapped but unreadable, so
// a stale alias faults instead of exposing bytes.
bool guest_window_protect(GuestWindow* window, u32 guest_offset, iz size, GuestWindowAccess access);

// True when every byte of the guest range is mapped with at least `write ?
// ReadWrite : Read` access. Gaps are guards in the reservation.
// ps1_docs/system/memorymap.md
static inline bool guest_window_contains(GuestWindow const* window, u32 guest_offset, iz size,
                                         bool write = false) {
    if (!window || size <= 0) {
        return false;
    }
    iz end = (iz)guest_offset + size;
    if (end > window->size) {
        return false;
    }
    iz cursor = guest_offset;
    while (cursor < end) {
        bool found = false;
        for (u32 i = 0; i < window->view_count; i++) {
            GuestWindowView const& view = window->views[i];
            iz view_end = (iz)view.guest_offset + view.size;
            bool readable = view.access != GuestWindowAccess::None;
            bool accessible = write ? view.access == GuestWindowAccess::ReadWrite : readable;
            if (cursor >= view.guest_offset && cursor < view_end && accessible) {
                cursor = view_end;
                found = true;
                break;
            }
        }
        if (!found) {
            return false;
        }
    }
    return true;
}
