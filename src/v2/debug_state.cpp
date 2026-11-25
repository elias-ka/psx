#include "debug_state.h"

#include "machine.h"

// Generated from the device structs by tools/gen_debug_state.py. The table
// uses offsetof/sizeof expressions compiled by the target compiler.
#include "debug_state_schema.inc"

inline constexpr u32 DEBUG_MIRROR_STRIDE = 0x10000;
inline constexpr u32 DEBUG_STATE_ALL =
    ((u32)1 << (u32)DebugSubsystem::Count) - 1u;

struct DebugState {
    Machine* machine;
    u8* mirrors;
    u8* card_fallback;
    u32 dirty_mask;
};

static_assert(sizeof(Machine) <= DEBUG_MIRROR_STRIDE, "Machine state exceeds its debug region");
static_assert(sizeof(Bus) <= DEBUG_MIRROR_STRIDE, "Bus state exceeds its debug region");
static_assert(sizeof(CodeCache) <= DEBUG_MIRROR_STRIDE, "Cache state exceeds its debug region");
static_assert(sizeof(Cpu) <= DEBUG_MIRROR_STRIDE, "CPU state exceeds its debug region");
static_assert(sizeof(Gpu) <= DEBUG_MIRROR_STRIDE, "GPU state exceeds its debug region");
static_assert(sizeof(Timers) <= DEBUG_MIRROR_STRIDE, "Timer state exceeds its debug region");
static_assert(sizeof(Dma) <= DEBUG_MIRROR_STRIDE, "DMA state exceeds its debug region");
static_assert(sizeof(Interrupts) <= DEBUG_MIRROR_STRIDE, "Interrupt state exceeds its debug region");
static_assert(sizeof(Spu) <= DEBUG_MIRROR_STRIDE, "SPU state exceeds its debug region");
static_assert(sizeof(Cdrom) <= DEBUG_MIRROR_STRIDE, "CD-ROM state exceeds its debug region");
static_assert(sizeof(Mdec) <= DEBUG_MIRROR_STRIDE, "MDEC state exceeds its debug region");
static_assert(sizeof(Sio0) <= DEBUG_MIRROR_STRIDE, "SIO0 state exceeds its debug region");
static_assert(sizeof(Disc) <= DEBUG_MIRROR_STRIDE, "Disc state exceeds its debug region");
static_assert(sizeof(Gte) <= DEBUG_MIRROR_STRIDE, "GTE state exceeds its debug region");

static constexpr DebugRegionInfo DEBUG_REGIONS[] = {
    {"machine", 0xE0000000u, sizeof(Machine), DebugSubsystem::Machine, false},
    {"bus", 0xE0010000u, sizeof(Bus), DebugSubsystem::Bus, false},
    {"cpu", 0xE0020000u, sizeof(Cpu), DebugSubsystem::Cpu, false},
    {"gpu", 0xE0030000u, sizeof(Gpu), DebugSubsystem::Gpu, false},
    {"timers", 0xE0040000u, sizeof(Timers), DebugSubsystem::Timers, false},
    {"dma", 0xE0050000u, sizeof(Dma), DebugSubsystem::Dma, false},
    {"interrupts", 0xE0060000u, sizeof(Interrupts), DebugSubsystem::Interrupts, false},
    {"spu", 0xE0070000u, sizeof(Spu), DebugSubsystem::Spu, false},
    {"cdrom", 0xE0080000u, sizeof(Cdrom), DebugSubsystem::Cdrom, false},
    {"mdec", 0xE0090000u, sizeof(Mdec), DebugSubsystem::Mdec, false},
    {"sio0", 0xE00A0000u, sizeof(Sio0), DebugSubsystem::Sio0, false},
    {"disc", 0xE00B0000u, sizeof(Disc), DebugSubsystem::Disc, false},
    {"gte", 0xE00C0000u, sizeof(Gte), DebugSubsystem::Gte, false},
    {"cache", 0xE00D0000u, sizeof(CodeCache), DebugSubsystem::Cache, false},
    {"vram", 0xF0000000u, GPU_VRAM_WIDTH * GPU_VRAM_HEIGHT * 2u, DebugSubsystem::Count, true},
    {"spu_ram", 0xF1000000u, SPU_RAM_SIZE, DebugSubsystem::Count, true},
    {"card0", 0xF2000000u, MEMORY_CARD_SIZE, DebugSubsystem::Count, true},
    {"card1", 0xF2020000u, MEMORY_CARD_SIZE, DebugSubsystem::Count, true},
    {"mdec_in", 0xF3000000u, MDEC_INPUT_WORDS * 4u, DebugSubsystem::Count, true},
    {"mdec_out", 0xF4000000u, MDEC_OUTPUT_BYTES, DebugSubsystem::Count, true},
};

static u8 const* live_base(Machine* machine, DebugSubsystem subsystem) {
    switch (subsystem) {
    case DebugSubsystem::Machine: return (u8 const*)machine;
    case DebugSubsystem::Bus: return (u8 const*)&machine->bus;
    case DebugSubsystem::Cache: return (u8 const*)&machine->cache;
    case DebugSubsystem::Cpu: return (u8 const*)&machine->cpu;
    case DebugSubsystem::Gpu: return (u8 const*)&machine->gpu;
    case DebugSubsystem::Timers: return (u8 const*)&machine->timers;
    case DebugSubsystem::Dma: return (u8 const*)&machine->dma;
    case DebugSubsystem::Interrupts: return (u8 const*)&machine->interrupts;
    case DebugSubsystem::Spu: return (u8 const*)&machine->spu;
    case DebugSubsystem::Cdrom: return (u8 const*)&machine->cdrom;
    case DebugSubsystem::Mdec: return (u8 const*)&machine->mdec;
    case DebugSubsystem::Sio0: return (u8 const*)&machine->sio0;
    case DebugSubsystem::Disc: return (u8 const*)&machine->cdrom.disc;
    case DebugSubsystem::Gte: return (u8 const*)&machine->cpu.gte;
    default: return nullptr;
    }
}

static DebugStructDesc const* struct_for_subsystem(DebugSubsystem subsystem) {
    for (u32 i = 0; i < (u32)countof(debug_all_structs); i++) {
        if (debug_all_structs[i]->subsystem == subsystem) {
            return debug_all_structs[i];
        }
    }
    return nullptr;
}

static void copy_struct(u8 const* src, u8* dst, DebugStructDesc const* desc) {
    CHECK(desc);
    for (u32 i = 0; i < desc->field_count; i++) {
        DebugFieldDesc const* field = &desc->fields[i];
        u8 const* field_src = src + field->offset;
        u8* field_dst = dst + field->offset;
        switch (field->kind) {
        case DebugFieldKind::Scalar:
            mem_copy(field_dst, field_src, (iz)field->size);
            break;
        case DebugFieldKind::Array:
            mem_copy(field_dst, field_src, (iz)(field->size * field->count));
            break;
        case DebugFieldKind::Struct:
            copy_struct(field_src, field_dst, field->element);
            break;
        case DebugFieldKind::ArrayOfStruct:
            for (u32 element = 0; element < field->count; element++) {
                copy_struct(field_src + element * field->size,
                            field_dst + element * field->size, field->element);
            }
            break;
        case DebugFieldKind::Child:
        case DebugFieldKind::Excluded:
            break;
        }
    }
}

static void build_mirror(DebugState* state, DebugSubsystem subsystem) {
    u32 index = (u32)subsystem;
    DebugStructDesc const* desc = struct_for_subsystem(subsystem);
    CHECK(desc);
    u8* dst = state->mirrors + index * DEBUG_MIRROR_STRIDE;
    mem_zero(dst, DEBUG_MIRROR_STRIDE);
    copy_struct(live_base(state->machine, subsystem), dst, desc);
    state->dirty_mask &= ~((u32)1 << index);
}

static DebugRegionInfo const* region_for_subsystem(DebugSubsystem subsystem) {
    for (u32 i = 0; i < (u32)countof(DEBUG_REGIONS); i++) {
        if (DEBUG_REGIONS[i].subsystem == subsystem) {
            return &DEBUG_REGIONS[i];
        }
    }
    return nullptr;
}

static u8 const* buffer_pointer(DebugState* state, DebugRegionInfo const& region) {
    Machine* machine = state->machine;
    if (region.base == 0xF0000000u) {
        return (u8 const*)machine->gpu.vram;
    }
    if (region.base == 0xF1000000u) {
        return machine->spu.ram;
    }
    if (region.base == 0xF2000000u) {
        return machine->sio0.port[0].card.data ? machine->sio0.port[0].card.data
                                               : state->card_fallback;
    }
    if (region.base == 0xF2020000u) {
        return machine->sio0.port[1].card.data ? machine->sio0.port[1].card.data
                                               : state->card_fallback;
    }
    if (region.base == 0xF3000000u) {
        return (u8 const*)machine->mdec.input;
    }
    if (region.base == 0xF4000000u) {
        return machine->mdec.output;
    }
    return nullptr;
}

DebugState* debug_state_create(Arena* arena, Machine* machine) {
    CHECK(arena);
    CHECK(machine);
    DebugState* state = push_struct(arena, DebugState);
    state->machine = machine;
    state->mirrors = push_array(arena, u8, (iz)DebugSubsystem::Count * DEBUG_MIRROR_STRIDE);
    state->card_fallback = push_array(arena, u8, MEMORY_CARD_SIZE);
    state->dirty_mask = DEBUG_STATE_ALL;
    return state;
}

void debug_state_invalidate(DebugState* state) {
    CHECK(state);
    state->dirty_mask = DEBUG_STATE_ALL;
}

void debug_state_invalidate_subsystem(DebugState* state, DebugSubsystem subsystem) {
    CHECK(state);
    if ((u32)subsystem < (u32)DebugSubsystem::Count) {
        state->dirty_mask |= (u32)1 << (u32)subsystem;
    }
}

u32 debug_state_region_count() { return (u32)countof(DEBUG_REGIONS); }

DebugRegionInfo const& debug_state_region(u32 index) {
    CHECK(index < (u32)countof(DEBUG_REGIONS));
    return DEBUG_REGIONS[index];
}

bool debug_state_region_lookup(u32 address, DebugRegionInfo const** region, u32* offset) {
    for (u32 i = 0; i < (u32)countof(DEBUG_REGIONS); i++) {
        DebugRegionInfo const& candidate = DEBUG_REGIONS[i];
        if (address >= candidate.base && address - candidate.base < candidate.size) {
            if (region) {
                *region = &candidate;
            }
            if (offset) {
                *offset = address - candidate.base;
            }
            return true;
        }
    }
    return false;
}

bool debug_state_read(DebugState* state, DebugSubsystem subsystem, u32 offset, u32 len,
                      void* dst) {
    CHECK(state);
    CHECK(dst || len == 0);
    if ((u32)subsystem >= (u32)DebugSubsystem::Count) {
        return false;
    }
    DebugRegionInfo const* region = region_for_subsystem(subsystem);
    if (!region || offset > region->size || len > region->size - offset) {
        return false;
    }
    if ((state->dirty_mask & ((u32)1 << (u32)subsystem)) != 0) {
        build_mirror(state, subsystem);
    }
    mem_copy(dst, state->mirrors + (u32)subsystem * DEBUG_MIRROR_STRIDE + offset, (iz)len);
    return true;
}

bool debug_state_read_address(DebugState* state, u32 address, u32 len, void* dst) {
    CHECK(state);
    CHECK(dst || len == 0);

    for (u32 i = 0; i < (u32)countof(DEBUG_REGIONS); i++) {
        DebugRegionInfo const& region = DEBUG_REGIONS[i];
        if (address < region.base || address - region.base >= region.size) {
            continue;
        }
        u32 offset = address - region.base;
        if (len > region.size - offset) {
            return false;
        }
        if (!region.is_buffer) {
            return debug_state_read(state, region.subsystem, offset, len, dst);
        }
        u8 const* data = buffer_pointer(state, region);
        if (!data) {
            return false;
        }
        mem_copy(dst, data + offset, (iz)len);
        return true;
    }
    return false;
}

struct DebugPathSegment {
    Str name;
    u32 indices[2];
    u8 index_count;
};

struct DebugResolved {
    DebugSubsystem subsystem;
    DebugStructDesc const* desc;
    u32 base;
    DebugFieldDesc const* field;
    u32 field_offset;
    u32 element_index;
    bool array_element;
};

static bool parse_path(Str path, DebugPathSegment* segments, u32 capacity, u32* count) {
    u32 segment_count = 0;
    while (path.len > 0) {
        if (segment_count >= capacity) {
            return false;
        }
        DebugPathSegment& segment = segments[segment_count];
        segment = {};
        iz name_len = 0;
        while (name_len < path.len && path.data[name_len] != '.' &&
               path.data[name_len] != '[') {
            name_len++;
        }
        if (name_len == 0) {
            return false;
        }
        segment.name = str_take_head(path, name_len);
        path = str_cut_head(path, name_len);

        while (path.len > 0 && path.data[0] == '[') {
            if (segment.index_count >= 2) {
                return false;
            }
            path = str_cut_head(path, 1);
            u32 index = 0;
            iz digits = 0;
            while (digits < path.len && path.data[digits] >= '0' && path.data[digits] <= '9') {
                u32 digit = (u32)(path.data[digits] - '0');
                index = index * 10u + digit;
                digits++;
            }
            if (digits == 0 || digits >= path.len || path.data[digits] != ']') {
                return false;
            }
            segment.indices[segment.index_count++] = index;
            path = str_cut_head(path, digits + 1);
        }

        segment_count++;
        if (path.len == 0) {
            break;
        }
        if (path.data[0] != '.') {
            return false;
        }
        path = str_cut_head(path, 1);
        if (path.len == 0) {
            return false;
        }
    }
    *count = segment_count;
    return segment_count > 0;
}

static u32 flat_index(DebugPathSegment const& segment, DebugFieldDesc const* field,
                      bool* ok) {
    *ok = false;
    if (segment.index_count != field->rank || field->rank == 0) {
        return 0;
    }
    u32 index = 0;
    u32 stride = 1;
    for (iz i = (iz)segment.index_count - 1; i >= 0; i--) {
        if (segment.indices[i] >= field->dims[i]) {
            return 0;
        }
        index += segment.indices[i] * stride;
        stride *= field->dims[i];
    }
    if (index >= field->count) {
        return 0;
    }
    *ok = true;
    return index;
}

static DebugFieldDesc const* find_field(DebugStructDesc const* desc, Str name) {
    for (u32 i = 0; i < desc->field_count; i++) {
        if (str_from_cstr(desc->fields[i].name) == name) {
            return &desc->fields[i];
        }
    }
    return nullptr;
}

static bool resolve_path(Str path, DebugResolved* out) {
    DebugPathSegment segments[8] = {};
    u32 segment_count = 0;
    if (!parse_path(path, segments, (u32)countof(segments), &segment_count)) {
        return false;
    }
    DebugSubsystem subsystem = DebugSubsystem::Count;
    if (!debug_subsystem_from_name(segments[0].name, &subsystem)) {
        return false;
    }
    DebugStructDesc const* desc = struct_for_subsystem(subsystem);
    if (!desc) {
        return false;
    }

    DebugResolved resolved = {};
    resolved.subsystem = subsystem;
    resolved.desc = desc;
    resolved.base = 0;
    resolved.field = nullptr;
    resolved.field_offset = 0;
    resolved.element_index = DEBUG_FIELD_NO_INDEX;
    resolved.array_element = false;

    for (u32 i = 1; i < segment_count; i++) {
        DebugFieldDesc const* field = find_field(desc, segments[i].name);
        if (!field) {
            return false;
        }
        u32 field_offset = resolved.base + field->offset;

        if (field->kind == DebugFieldKind::Child) {
            if (segments[i].index_count != 0) {
                return false;
            }
            subsystem = field->child;
            desc = struct_for_subsystem(subsystem);
            if (!desc) {
                return false;
            }
            resolved.subsystem = subsystem;
            resolved.desc = desc;
            resolved.base = 0;
            resolved.field = field;
            resolved.field_offset = field_offset;
            resolved.element_index = DEBUG_FIELD_NO_INDEX;
            resolved.array_element = false;
            continue;
        }

        if (field->kind == DebugFieldKind::Excluded) {
            if (segments[i].index_count != 0 || i + 1 != segment_count) {
                return false;
            }
            resolved.field = field;
            resolved.field_offset = field_offset;
            return (*out = resolved, true);
        }

        if (field->kind == DebugFieldKind::Scalar) {
            if (segments[i].index_count != 0 || i + 1 != segment_count) {
                return false;
            }
            resolved.field = field;
            resolved.field_offset = field_offset;
            return (*out = resolved, true);
        }

        if (field->kind == DebugFieldKind::Struct) {
            if (segments[i].index_count != 0) {
                return false;
            }
            if (i + 1 == segment_count) {
                resolved.desc = field->element;
                resolved.base = field_offset;
                resolved.field = field;
                resolved.field_offset = field_offset;
                return (*out = resolved, true);
            }
            desc = field->element;
            resolved.desc = desc;
            resolved.base = field_offset;
            continue;
        }

        if (field->kind == DebugFieldKind::ArrayOfStruct) {
            if (segments[i].index_count == 0) {
                if (i + 1 != segment_count) {
                    return false;
                }
                resolved.field = field;
                resolved.field_offset = field_offset;
                resolved.element_index = DEBUG_FIELD_NO_INDEX;
                return (*out = resolved, true);
            }
            bool ok = false;
            u32 index = flat_index(segments[i], field, &ok);
            if (!ok) {
                return false;
            }
            field_offset += index * field->size;
            if (i + 1 == segment_count) {
                resolved.desc = field->element;
                resolved.base = field_offset;
                resolved.field = field;
                resolved.field_offset = field_offset;
                resolved.element_index = index;
                resolved.array_element = true;
                return (*out = resolved, true);
            }
            desc = field->element;
            resolved.desc = desc;
            resolved.base = field_offset;
            continue;
        }

        if (field->kind == DebugFieldKind::Array) {
            if (segments[i].index_count == 0) {
                if (i + 1 != segment_count) {
                    return false;
                }
                resolved.field = field;
                resolved.field_offset = field_offset;
                return (*out = resolved, true);
            }
            bool ok = false;
            u32 index = flat_index(segments[i], field, &ok);
            if (!ok || i + 1 != segment_count) {
                return false;
            }
            resolved.field = field;
            resolved.field_offset = field_offset + index * field->size;
            resolved.element_index = index;
            resolved.array_element = true;
            return (*out = resolved, true);
        }
    }

    *out = resolved;
    return true;
}

static void set_path(DebugFieldView* view, Str text) {
    iz len = text.len < (iz)sizeof(view->path) - 1 ? text.len : (iz)sizeof(view->path) - 1;
    if (len > 0) {
        mem_copy(view->path, text.data, len);
    }
    view->path[len] = 0;
    view->path_len = (u16)len;
}

static u32 field_data_size(DebugFieldDesc const* field, u32 index) {
    switch (field->kind) {
    case DebugFieldKind::Scalar: return field->size;
    case DebugFieldKind::Array: return index == DEBUG_FIELD_NO_INDEX
                                           ? field->size * field->count
                                           : field->size;
    case DebugFieldKind::Struct: return field->size;
    case DebugFieldKind::ArrayOfStruct: return index == DEBUG_FIELD_NO_INDEX
                                                   ? field->size * field->count
                                                   : field->size;
    case DebugFieldKind::Child:
    case DebugFieldKind::Excluded:
        return 0;
    }
    return 0;
}

static void fill_view(DebugState* state, DebugResolved const& resolved, DebugFieldDesc const* field,
                      u32 offset, u32 index, bool array_element, Str path,
                      DebugFieldView* view) {
    *view = {};
    set_path(view, path);
    view->subsystem = resolved.subsystem;
    view->type = field ? field->type : DebugValueType::Struct;
    view->kind = field ? field->kind : DebugFieldKind::Struct;
    view->category = field ? field->category : DebugFieldCategory::Guest;
    view->decoder = field ? field->decoder : DebugDecoder::None;
    view->exclusion = field ? field->exclusion : nullptr;
    view->offset = offset;
    view->size = field ? field->size : 0;
    view->count = field ? field->count : 0;
    view->index = index;
    view->data = nullptr;
    view->data_size = 0;
    view->child = field ? field->child : DebugSubsystem::Count;

    if (!field || field->kind == DebugFieldKind::Child ||
        field->kind == DebugFieldKind::Excluded) {
        return;
    }

    DebugRegionInfo const* region = region_for_subsystem(resolved.subsystem);
    CHECK(region);
    if ((state->dirty_mask & ((u32)1 << (u32)resolved.subsystem)) != 0) {
        build_mirror(state, resolved.subsystem);
    }
    view->data = state->mirrors + (u32)resolved.subsystem * DEBUG_MIRROR_STRIDE + offset;
    if (field->kind == DebugFieldKind::ArrayOfStruct && array_element) {
        view->kind = DebugFieldKind::Struct;
        view->count = 1;
    } else if (field->kind == DebugFieldKind::Array && array_element) {
        view->kind = DebugFieldKind::Scalar;
        view->count = 1;
    }
    view->data_size = field_data_size(field, index);
}

bool debug_state_get(DebugState* state, Str path, DebugFieldView* out) {
    CHECK(state);
    CHECK(out);
    DebugResolved resolved = {};
    if (!resolve_path(path, &resolved)) {
        return false;
    }
    if (!resolved.field) {
        return false;
    }
    fill_view(state, resolved, resolved.field, resolved.field_offset, resolved.element_index,
              resolved.array_element, path, out);
    return true;
}

struct PathBuffer {
    char data[DEBUG_FIELD_PATH_MAX];
    u16 len;
};

static void path_init(PathBuffer* path, Str prefix) {
    iz len = prefix.len < (iz)sizeof(path->data) - 1 ? prefix.len : (iz)sizeof(path->data) - 1;
    if (len > 0) {
        mem_copy(path->data, prefix.data, len);
    }
    path->len = (u16)len;
}

static bool path_append(PathBuffer* path, Str suffix) {
    if (path->len + suffix.len >= sizeof(path->data)) {
        return false;
    }
    if (path->len > 0) {
        path->data[path->len++] = '.';
    }
    mem_copy(path->data + path->len, suffix.data, suffix.len);
    path->len += (u16)suffix.len;
    return true;
}

static bool path_append_index(PathBuffer* path, u32 index) {
    char digits[16] = {};
    iz count = 0;
    do {
        digits[count++] = (char)('0' + index % 10u);
        index /= 10u;
    } while (index != 0);
    if (path->len + (uz)count + 2 >= sizeof(path->data)) {
        return false;
    }
    path->data[path->len++] = '[';
    for (iz i = count - 1; i >= 0; i--) {
        path->data[path->len++] = digits[i];
    }
    path->data[path->len++] = ']';
    return true;
}

static void list_field(DebugState* state, DebugResolved const& resolved,
                       DebugStructDesc const* desc, u32 base, PathBuffer* path, u32 depth,
                       DebugFieldCategory category, u32 limit, DebugFieldVisitor visitor,
                       void* ctx);

static void list_struct(DebugState* state, DebugSubsystem subsystem, DebugStructDesc const* desc,
                        u32 base, PathBuffer* path, u32 depth, DebugFieldCategory category,
                        u32 limit, DebugFieldVisitor visitor, void* ctx) {
    for (u32 i = 0; i < desc->field_count; i++) {
        DebugFieldDesc const* field = &desc->fields[i];
        if (category != DebugFieldCategory::Count && field->category != category) {
            continue;
        }
        PathBuffer child_path = *path;
        if (!path_append(&child_path, str_from_cstr(field->name))) {
            continue;
        }
        DebugResolved field_resolved = {};
        field_resolved.subsystem = subsystem;
        field_resolved.desc = desc;
        field_resolved.base = base;
        field_resolved.field = field;
        field_resolved.field_offset = base + field->offset;
        field_resolved.element_index = DEBUG_FIELD_NO_INDEX;
        DebugFieldView view = {};
        fill_view(state, field_resolved, field, field_resolved.field_offset,
                  DEBUG_FIELD_NO_INDEX, false, {child_path.data, child_path.len}, &view);
        visitor(ctx, view);

        if (depth <= 1) {
            continue;
        }

        if (field->kind == DebugFieldKind::Struct) {
            list_struct(state, subsystem, field->element, field_resolved.field_offset,
                        &child_path, depth - 1, category, limit, visitor, ctx);
        } else if (field->kind == DebugFieldKind::Child) {
            DebugStructDesc const* child_desc = struct_for_subsystem(field->child);
            if (child_desc) {
                list_struct(state, field->child, child_desc, 0, &child_path, depth - 1,
                            category, limit, visitor, ctx);
            }
        } else if (field->kind == DebugFieldKind::ArrayOfStruct && limit > 0) {
            u32 count = field->count < limit ? field->count : limit;
            for (u32 element = 0; element < count; element++) {
                PathBuffer element_path = child_path;
                if (!path_append_index(&element_path, element)) {
                    break;
                }
                list_struct(state, subsystem, field->element,
                            field_resolved.field_offset + element * field->size, &element_path,
                            depth - 1, category, limit, visitor, ctx);
            }
        }
    }
}

static void list_field(DebugState* state, DebugResolved const& resolved,
                       DebugStructDesc const* desc, u32 base, PathBuffer* path, u32 depth,
                       DebugFieldCategory category, u32 limit, DebugFieldVisitor visitor,
                       void* ctx) {
    if (!resolved.field) {
        list_struct(state, resolved.subsystem, desc, base, path, depth, category, limit,
                    visitor, ctx);
        return;
    }

    DebugFieldDesc const* field = resolved.field;
    if (field->kind == DebugFieldKind::Child) {
        DebugFieldView view = {};
        fill_view(state, resolved, field, resolved.field_offset, DEBUG_FIELD_NO_INDEX, false,
                  {path->data, path->len}, &view);
        visitor(ctx, view);
        if (depth > 1) {
            DebugStructDesc const* child_desc = struct_for_subsystem(field->child);
            if (child_desc) {
                list_struct(state, field->child, child_desc, 0, path, depth - 1, category,
                            limit, visitor, ctx);
            }
        }
        return;
    }

    if (field->kind == DebugFieldKind::Struct) {
        list_struct(state, resolved.subsystem, field->element, resolved.field_offset, path,
                    depth, category, limit, visitor, ctx);
        return;
    }

    if (field->kind == DebugFieldKind::ArrayOfStruct && resolved.element_index == DEBUG_FIELD_NO_INDEX) {
        DebugFieldView view = {};
        fill_view(state, resolved, field, resolved.field_offset, DEBUG_FIELD_NO_INDEX, false,
                  {path->data, path->len}, &view);
        visitor(ctx, view);
        if (depth > 1 && limit > 0) {
            u32 count = field->count < limit ? field->count : limit;
            for (u32 element = 0; element < count; element++) {
                PathBuffer element_path = *path;
                if (!path_append_index(&element_path, element)) {
                    break;
                }
                list_struct(state, resolved.subsystem, field->element,
                            resolved.field_offset + element * field->size, &element_path,
                            depth - 1, category, limit, visitor, ctx);
            }
        }
        return;
    }

    DebugFieldView view = {};
    fill_view(state, resolved, field, resolved.field_offset, resolved.element_index,
              resolved.array_element, {path->data, path->len}, &view);
    visitor(ctx, view);
}

void debug_state_list(DebugState* state, Str path, u32 depth, DebugFieldCategory category,
                      u32 limit, DebugFieldVisitor visitor, void* ctx) {
    CHECK(state);
    CHECK(visitor);
    if (depth == 0) {
        depth = 1;
    }
    DebugResolved resolved = {};
    if (!resolve_path(path, &resolved)) {
        return;
    }
    PathBuffer prefix = {};
    path_init(&prefix, path);
    if (!resolved.field) {
        list_struct(state, resolved.subsystem, resolved.desc, resolved.base, &prefix, depth,
                    category, limit, visitor, ctx);
        return;
    }
    if (resolved.field->kind == DebugFieldKind::Struct) {
        list_struct(state, resolved.subsystem, resolved.desc, resolved.base, &prefix, depth,
                    category, limit, visitor, ctx);
        return;
    }
    list_field(state, resolved, resolved.desc, resolved.base, &prefix, depth, category, limit,
               visitor, ctx);
}

Str debug_subsystem_name(DebugSubsystem subsystem) {
    switch (subsystem) {
    case DebugSubsystem::Machine: return "machine";
    case DebugSubsystem::Bus: return "bus";
    case DebugSubsystem::Cache: return "cache";
    case DebugSubsystem::Cpu: return "cpu";
    case DebugSubsystem::Gpu: return "gpu";
    case DebugSubsystem::Timers: return "timers";
    case DebugSubsystem::Dma: return "dma";
    case DebugSubsystem::Interrupts: return "interrupts";
    case DebugSubsystem::Spu: return "spu";
    case DebugSubsystem::Cdrom: return "cdrom";
    case DebugSubsystem::Mdec: return "mdec";
    case DebugSubsystem::Sio0: return "sio0";
    case DebugSubsystem::Disc: return "disc";
    case DebugSubsystem::Gte: return "gte";
    default: return "all";
    }
}

bool debug_subsystem_from_name(Str name, DebugSubsystem* out) {
    CHECK(out);
    if (name == "machine") { *out = DebugSubsystem::Machine; return true; }
    if (name == "bus") { *out = DebugSubsystem::Bus; return true; }
    if (name == "cache") { *out = DebugSubsystem::Cache; return true; }
    if (name == "cpu") { *out = DebugSubsystem::Cpu; return true; }
    if (name == "gpu") { *out = DebugSubsystem::Gpu; return true; }
    if (name == "timers") { *out = DebugSubsystem::Timers; return true; }
    if (name == "dma") { *out = DebugSubsystem::Dma; return true; }
    if (name == "interrupts" || name == "irq" || name == "interrupt") {
        *out = DebugSubsystem::Interrupts;
        return true;
    }
    if (name == "spu") { *out = DebugSubsystem::Spu; return true; }
    if (name == "cdrom" || name == "cd") { *out = DebugSubsystem::Cdrom; return true; }
    if (name == "mdec") { *out = DebugSubsystem::Mdec; return true; }
    if (name == "sio0") { *out = DebugSubsystem::Sio0; return true; }
    if (name == "disc") { *out = DebugSubsystem::Disc; return true; }
    if (name == "gte") { *out = DebugSubsystem::Gte; return true; }
    return false;
}

DebugStructDesc const* debug_state_struct_for_subsystem(DebugSubsystem subsystem) {
    return struct_for_subsystem(subsystem);
}

u32 debug_state_struct_count() { return (u32)countof(debug_all_structs); }

DebugStructDesc const* debug_state_struct_at(u32 index) {
    CHECK(index < (u32)countof(debug_all_structs));
    return debug_all_structs[index];
}

u32 debug_state_schema_version() { return DEBUG_STATE_SCHEMA_VERSION; }

u32 debug_state_build_tag() { return DEBUG_STATE_BUILD_TAG; }
