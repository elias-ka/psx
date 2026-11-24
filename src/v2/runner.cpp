#include "runner.h"

bool runner_name_add(NameList* list, Str name) {
    if (!list || list->count >= RUNNER_MAX_NAMES) {
        return false;
    }
    list->names[list->count++] = name;
    return true;
}

bool runner_name_selected(Str name, NameList const* list) {
    if (!list || list->count == 0) {
        return true;
    }
    for (iz i = 0; i < list->count; i++) {
        if (list->names[i] == name) {
            return true;
        }
    }
    return false;
}

Str path_stem(Str path) {
    if (path.len <= 0) {
        return {};
    }
    iz start = 0;
    for (iz i = 0; i < path.len; i++) {
        if (path.data[i] == '/' || path.data[i] == '\\') {
            start = i + 1;
        }
    }
    Str name = str_cut_head(path, start);
    iz dot = -1;
    for (iz i = 0; i < name.len; i++) {
        if (name.data[i] == '.') {
            dot = i;
        }
    }
    return dot >= 0 ? str_take_head(name, dot) : name;
}

iz split_fields(Str line, Str* fields, iz capacity) {
    if (!fields || capacity <= 0) {
        return 0;
    }
    iz count = 0;
    Str rest = line;
    while (count < capacity) {
        Cut cut = str_cut(rest, '|');
        fields[count++] = str_trim(cut.head);
        if (!cut.ok) {
            break;
        }
        rest = cut.tail;
    }
    return count;
}
