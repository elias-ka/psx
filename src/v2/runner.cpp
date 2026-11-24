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
