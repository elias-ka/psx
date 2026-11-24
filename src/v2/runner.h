#pragma once

#include "base.h"

// Shared command-line and manifest helpers for the v2 runners.

inline constexpr iz RUNNER_MAX_NAMES = 32;

struct NameList {
    Str names[RUNNER_MAX_NAMES];
    iz count = 0;
};

struct CommonOptions {
    char const* bios = nullptr;
    char const* manifest = nullptr;
    u32 budget = 0;
    NameList names;
};

[[nodiscard]] bool runner_name_add(NameList* list, Str name);
[[nodiscard]] bool runner_name_selected(Str name, NameList const* list);

// File stem: the last path component without its final extension.
[[nodiscard]] Str path_stem(Str path);

// Splits a trimmed manifest line at '|', trimming each field. Returns the
// number of fields written, up to `capacity`. A trailing separator produces an
// empty final field.
iz split_fields(Str line, Str* fields, iz capacity);
