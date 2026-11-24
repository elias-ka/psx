#include "disc.h"

// ISO9660 boot-executable lookup for the mounted image. The emulated CD-ROM
// serves the guest's own file reads; the host only needs the executable named
// by SYSTEM.CNF so it can hand it to the existing sideload hook.

namespace {

constexpr u32 ISO_DESCRIPTOR_LBA = 16;
constexpr iz ISO_BOOT_MAX_BYTES = 8 * 1024 * 1024;
constexpr iz ISO_CNF_MAX_BYTES = 4096;

struct IsoEntry {
    u32 lba;
    u32 size;
    u8 flags;
};

bool fail(Str* error, char const* message) {
    if (error) {
        *error = str_from_cstr(message);
    }
    return false;
}

u32 le32(u8 const* p) {
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

bool read_sector_data(Disc const* disc, u32 lba, u8* out) {
    DiscSector sector;
    if (!disc_read_sector(disc, lba, &sector)) {
        return false;
    }
    if (sector.data_length < DISC_USER_DATA_SIZE) {
        return false;
    }
    mem_copy(out, sector.raw + sector.data_offset, DISC_USER_DATA_SIZE);
    return true;
}

// Directory names carry a `;1` version and may end with a dot.
Str strip_name(char const* name, iz len) {
    iz n = len;
    for (iz i = 0; i < n; i++) {
        if (name[i] == ';') {
            n = i;
            break;
        }
    }
    if (n > 0 && name[n - 1] == '.') {
        n--;
    }
    return Str(name, n);
}

bool find_entry(Disc const* disc, IsoEntry dir, Str name, IsoEntry* out) {
    if ((dir.flags & 0x02) == 0 || dir.size == 0) {
        return false;
    }
    u32 sectors = (dir.size + DISC_USER_DATA_SIZE - 1) / DISC_USER_DATA_SIZE;
    for (u32 s = 0; s < sectors; s++) {
        u8 data[DISC_USER_DATA_SIZE];
        if (!read_sector_data(disc, dir.lba + s, data)) {
            return false;
        }
        iz pos = 0;
        while (pos + 34 <= DISC_USER_DATA_SIZE) {
            u8 record_len = data[pos];
            if (record_len == 0) {
                break;
            }
            if (record_len < 34 || pos + record_len > DISC_USER_DATA_SIZE) {
                return false;
            }
            u8 const* record = data + pos;
            u8 name_len = record[32];
            if (33 + (iz)name_len > (iz)record_len) {
                return false;
            }
            if (name_len > 0 && record[33] != 0 && record[33] != 1 &&
                str_equal_fold(strip_name((char const*)(record + 33), name_len), name)) {
                out->lba = le32(record + 2);
                out->size = le32(record + 10);
                out->flags = record[25];
                return true;
            }
            pos += record_len;
        }
    }
    return false;
}

bool read_entry(Disc const* disc, IsoEntry entry, u8* dst, iz size) {
    if (size < 0 || (u32)size > entry.size) {
        return false;
    }
    iz done = 0;
    u32 lba = entry.lba;
    while (done < size) {
        u8 sector[DISC_USER_DATA_SIZE];
        if (!read_sector_data(disc, lba, &sector[0])) {
            return false;
        }
        iz chunk = size - done;
        if (chunk > DISC_USER_DATA_SIZE) {
            chunk = DISC_USER_DATA_SIZE;
        }
        mem_copy(dst + done, sector, chunk);
        done += chunk;
        lba++;
    }
    return true;
}

bool resolve_entry(Disc const* disc, IsoEntry root, Str path, IsoEntry* out) {
    IsoEntry current = root;
    while (path.len > 0) {
        Cut cut = str_cut(path, '/');
        Str part = cut.head;
        path = cut.tail;
        if (part.len == 0) {
            continue;
        }
        part = strip_name(part.data, part.len);
        if (part.len == 0) {
            continue;
        }
        IsoEntry found{};
        if (!find_entry(disc, current, part, &found)) {
            return false;
        }
        current = found;
    }
    *out = current;
    return true;
}

Str normalize_boot_path(Str value, u8* buffer, iz capacity) {
    value = str_trim(value);
    if (value.len >= 6 &&
        str_equal_fold(str_take_head(value, 6), str_from_cstr("cdrom:"))) {
        value = str_cut_head(value, 6);
    }
    iz n = 0;
    for (iz i = 0; i < value.len && n < capacity; i++) {
        u8 c = (u8)value.data[i];
        if (c == '\\') {
            c = '/';
        }
        buffer[n++] = c;
    }
    Str path((char const*)buffer, n);
    path = str_trim(path);
    while (path.len > 0 && path.data[0] == '/') {
        path = str_cut_head(path, 1);
    }
    return path;
}

} // namespace

bool disc_boot_exe(Disc const* disc, Arena* arena, Str* out_data, Str* out_name, Str* error) {
    *out_data = {};
    *out_name = {};

    if (!disc || !disc->present) {
        return fail(error, "no disc mounted");
    }

    u8 descriptor[DISC_USER_DATA_SIZE];
    if (!read_sector_data(disc, ISO_DESCRIPTOR_LBA, descriptor)) {
        return fail(error, "disc has no volume descriptor");
    }
    if (memcmp(descriptor + 1, "CD001", 5) != 0) {
        return fail(error, "disc is not ISO9660");
    }

    IsoEntry root{le32(descriptor + 156 + 2), le32(descriptor + 156 + 10),
                  descriptor[156 + 25]};
    if ((root.flags & 0x02) == 0 || root.size == 0) {
        return fail(error, "disc root directory is invalid");
    }

    IsoEntry config{};
    if (!find_entry(disc, root, str_from_cstr("SYSTEM.CNF"), &config)) {
        return fail(error, "disc has no SYSTEM.CNF");
    }
    if (config.size == 0 || config.size > ISO_CNF_MAX_BYTES) {
        return fail(error, "SYSTEM.CNF has an invalid size");
    }
    u8 config_data[ISO_CNF_MAX_BYTES];
    if (!read_entry(disc, config, config_data, (iz)config.size)) {
        return fail(error, "could not read SYSTEM.CNF");
    }

    Str text((char const*)config_data, (iz)config.size);
    Str boot;
    while (text.len > 0) {
        Cut line = str_cut(text, '\n');
        text = line.tail;
        Str row = str_trim(line.head);
        Cut equals = str_cut(row, '=');
        if (equals.ok && str_equal_fold(str_trim(equals.head), str_from_cstr("BOOT"))) {
            boot = str_trim(equals.tail);
            break;
        }
    }
    if (boot.len == 0) {
        return fail(error, "SYSTEM.CNF has no BOOT line");
    }

    u8 path_buffer[256];
    Str path = normalize_boot_path(boot, path_buffer, (iz)sizeof(path_buffer));
    if (path.len == 0) {
        return fail(error, "SYSTEM.CNF names an empty boot path");
    }

    IsoEntry executable{};
    if (!resolve_entry(disc, root, path, &executable)) {
        return fail(error, "disc boot executable not found");
    }
    if (executable.size < 8 || executable.size > ISO_BOOT_MAX_BYTES) {
        return fail(error, "disc boot executable has an invalid size");
    }

    u8* data = push_bytes(arena, (iz)executable.size);
    if (!read_entry(disc, executable, data, (iz)executable.size)) {
        return fail(error, "could not read the disc boot executable");
    }
    if (memcmp(data, "PS-X EXE", 8) != 0) {
        return fail(error, "disc boot executable is not a PS-EXE");
    }

    *out_data = Str((char const*)data, (iz)executable.size);

    Str file_name = path;
    for (iz i = path.len; i > 0; i--) {
        if (path.data[i - 1] == '/') {
            file_name = Str(path.data + i, path.len - i);
            break;
        }
    }
    *out_name = str_clone(arena, strip_name(file_name.data, file_name.len));
    return true;
}
