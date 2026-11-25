#include "debug_server.h"

#include "debug_state.h"
#include "machine.h"
#include "rsp.h"

#include <cstdarg>
#include <cstdio>

enum class RegKind : u8 {
    Gpr,
    Lo,
    Hi,
    Pc,
    Cop0,
    GteData,
    GteCtrl,
};

enum : u32 {
    DEBUG_MAX_BREAKPOINTS = 64,
    DEBUG_REG_COUNT = 32 + 3 + 5 + 64,
};

struct RegDef {
    char name[16];
    RegKind kind;
    u8 index;
    bool writable;
};

struct Breakpoint {
    u32 pc;
    bool used;
};

struct DebugServer {
    Arena* arena;
    Machine* machine;
    DebugState* state;
    char host[64];
    u16 port;
    u16 bound_port;
    OsSocket listener;
    OsSocket client;

    bool wait;
    bool break_at_entry;
    bool halted;
    bool single_step;
    bool no_ack;
    bool skip_valid;
    bool ram_entry_armed;
    u32 skip_pc;

    RegDef regs[DEBUG_REG_COUNT];
    u32 reg_count;
    char xml[16384];
    u32 xml_len;
    Breakpoint breakpoints[DEBUG_MAX_BREAKPOINTS];

    char packet[RSP_PACKET_MAX];
    char response[RSP_ENCODED_MAX];
    char scratch[RSP_PACKET_MAX];
    char text[16384];
};

struct TextBuffer {
    char* data;
    iz cap;
    iz len;
};

static void text_append(TextBuffer* text, Str value) {
    if (text->len + value.len >= text->cap) {
        value.len = text->cap > text->len ? text->cap - text->len - 1 : 0;
    }
    if (value.len > 0) {
        mem_copy(text->data + text->len, value.data, value.len);
        text->len += value.len;
    }
}

static void text_appendf(TextBuffer* text, char const* format, ...) {
    if (text->len >= text->cap - 1) {
        return;
    }
    va_list args;
    va_start(args, format);
    int written = std::vsnprintf(text->data + text->len, (size_t)(text->cap - text->len), format,
                                 args);
    va_end(args);
    if (written > 0) {
        text->len += (iz)written;
        if (text->len >= text->cap) {
            text->len = text->cap - 1;
        }
    }
}

static void appendf(char* out, iz cap, u32* len, char const* format, ...) {
    if (*len >= (u32)cap) {
        return;
    }
    va_list args;
    va_start(args, format);
    int written = std::vsnprintf(out + *len, (size_t)((iz)cap - *len), format, args);
    va_end(args);
    if (written > 0) {
        *len += (u32)written;
        if (*len >= (u32)cap) {
            *len = (u32)cap - 1;
        }
    }
}

static u32 parse_hex_u32(char const* text, iz len) {
    u32 value = 0;
    for (iz i = 0; i < len; i++) {
        char c = text[i];
        u32 digit = 0;
        if (c >= '0' && c <= '9') {
            digit = (u32)(c - '0');
        } else if (c >= 'a' && c <= 'f') {
            digit = (u32)(c - 'a' + 10);
        } else if (c >= 'A' && c <= 'F') {
            digit = (u32)(c - 'A' + 10);
        } else {
            break;
        }
        value = value * 16u + digit;
    }
    return value;
}

static u32 parse_dec_u32(char const* text, iz len) {
    u32 value = 0;
    for (iz i = 0; i < len; i++) {
        if (text[i] < '0' || text[i] > '9') {
            break;
        }
        value = value * 10u + (u32)(text[i] - '0');
    }
    return value;
}

static void parse_address(Str address, char* host, iz host_cap, u16* port) {
    mem_set(host, 0, host_cap);
    *port = 1234;
    if (address.len == 0) {
        mem_copy(host, "127.0.0.1", 9);
        return;
    }
    iz colon = -1;
    for (iz i = 0; i < address.len; i++) {
        if (address.data[i] == ':') {
            colon = i;
        }
    }
    Str host_part = colon >= 0 ? str_take_head(address, colon) : Str{};
    Str port_part = colon >= 0 ? str_cut_head(address, colon + 1) : address;
    if (host_part.len > 0) {
        iz copy = host_part.len < host_cap - 1 ? host_part.len : host_cap - 1;
        mem_copy(host, host_part.data, copy);
    } else {
        mem_copy(host, "127.0.0.1", 9);
    }
    *port = (u16)parse_dec_u32(port_part.data, port_part.len);
}

static void init_registers(DebugServer* server) {
    u32 at = 0;
    for (u32 i = 0; i < 32; i++) {
        RegDef& reg = server->regs[at++];
        std::snprintf(reg.name, sizeof(reg.name), "r%u", i);
        reg.kind = RegKind::Gpr;
        reg.index = (u8)i;
        reg.writable = i != 0;
    }
    server->regs[at++] = {"lo", RegKind::Lo, 0, true};
    server->regs[at++] = {"hi", RegKind::Hi, 0, true};
    server->regs[at++] = {"pc", RegKind::Pc, 0, true};

    static constexpr char const* CP0_NAMES[] = {"sr", "badvaddr", "cause", "epc", "prid"};
    static constexpr u8 CP0_INDEX[] = {12, 8, 13, 14, 15};
    for (u32 i = 0; i < 5; i++) {
        RegDef& reg = server->regs[at++];
        std::snprintf(reg.name, sizeof(reg.name), "%s", CP0_NAMES[i]);
        reg.kind = RegKind::Cop0;
        reg.index = CP0_INDEX[i];
        reg.writable = i != 4;
    }
    for (u32 i = 0; i < 32; i++) {
        RegDef& reg = server->regs[at++];
        std::snprintf(reg.name, sizeof(reg.name), "gte_data%u", i);
        reg.kind = RegKind::GteData;
        reg.index = (u8)i;
        reg.writable = true;
    }
    for (u32 i = 0; i < 32; i++) {
        RegDef& reg = server->regs[at++];
        std::snprintf(reg.name, sizeof(reg.name), "gte_ctrl%u", i);
        reg.kind = RegKind::GteCtrl;
        reg.index = (u8)i;
        reg.writable = true;
    }
    server->reg_count = at;
}

static void build_xml(DebugServer* server) {
    u32 len = 0;
    appendf(server->xml, (iz)sizeof(server->xml), &len,
            "<?xml version=\"1.0\"?>\n<target version=\"1.0\">\n"
            "<architecture>mips</architecture>\n"
            "<feature name=\"org.gnu.gdb.mips.cpu\">\n");
    u32 feature_end = 32 + 3;
    for (u32 i = 0; i < server->reg_count; i++) {
        if (i == feature_end) {
            appendf(server->xml, (iz)sizeof(server->xml), &len,
                    "</feature>\n<feature name=\"psx.cop0\">\n");
        } else if (i == feature_end + 5) {
            appendf(server->xml, (iz)sizeof(server->xml), &len,
                    "</feature>\n<feature name=\"psx.gte\">\n");
        }
        RegDef const& reg = server->regs[i];
        char const* generic = i == 32 + 2 ? " generic=\"pc\"" : (i == 29 ? " generic=\"sp\"" : "");
        char const* type = i == 32 + 2 ? "code_ptr" : "uint32";
        appendf(server->xml, (iz)sizeof(server->xml), &len,
                "<reg name=\"%s\" bitsize=\"32\" type=\"%s\" regnum=\"%u\"%s/>\n", reg.name,
                type, i, generic);
    }
    appendf(server->xml, (iz)sizeof(server->xml), &len, "</feature>\n</target>\n");
    server->xml_len = len;
}

static u32 read_reg(DebugServer* server, RegDef const& reg) {
    Machine* machine = server->machine;
    switch (reg.kind) {
    case RegKind::Gpr: return machine->cpu.gpr[reg.index];
    case RegKind::Lo: return machine->cpu.lo;
    case RegKind::Hi: return machine->cpu.hi;
    case RegKind::Pc: return machine->cpu.pc;
    case RegKind::Cop0: return machine->cpu.cop0[reg.index];
    case RegKind::GteData: return gte_read_data(&machine->cpu.gte, reg.index);
    case RegKind::GteCtrl: return gte_read_control(&machine->cpu.gte, reg.index);
    }
    return 0;
}

static void write_reg(DebugServer* server, RegDef const& reg, u32 value) {
    Machine* machine = server->machine;
    if (!reg.writable) {
        return;
    }
    switch (reg.kind) {
    case RegKind::Gpr:
        if (reg.index != 0) {
            machine->cpu.gpr[reg.index] = value;
        }
        break;
    case RegKind::Lo: machine->cpu.lo = value; break;
    case RegKind::Hi: machine->cpu.hi = value; break;
    case RegKind::Pc:
        machine->cpu.pc = value;
        machine->cpu.next_pc = value + 4;
        machine->cpu.current_pc = value;
        machine->cpu.delay_next = false;
        machine->cpu.in_delay_slot = false;
        machine->cpu.pending_load.valid = false;
        machine->cpu.previous_load.valid = false;
        machine->cpu.exception_taken = false;
        break;
    case RegKind::Cop0:
        machine->cpu.cop0[reg.index] = value;
        if (reg.index == COP0_SR) {
            interrupts_update_cpu(&machine->interrupts, &machine->cpu);
        }
        break;
    case RegKind::GteData: gte_write_data(&machine->cpu.gte, reg.index, value); break;
    case RegKind::GteCtrl: gte_write_control(&machine->cpu.gte, reg.index, value); break;
    }
}

static bool send_all(DebugServer* server, char const* data, iz len) {
    iz sent = 0;
    while (sent < len) {
        iz n = os_socket_send(server->client, data + sent, len - sent);
        if (n <= 0) {
            return false;
        }
        sent += n;
    }
    return true;
}

static void send_packet(DebugServer* server, char const* payload, iz len) {
    iz encoded = rsp_encode_packet(server->response, (iz)sizeof(server->response), payload, len);
    if (encoded > 0) {
        send_all(server, server->response, encoded);
    }
}

static void send_empty(DebugServer* server) { send_packet(server, "", 0); }

static void send_error(DebugServer* server) { send_packet(server, "E01", 3); }

static void send_ok(DebugServer* server) { send_packet(server, "OK", 2); }

static void send_stop(DebugServer* server, char signal, bool swbreak) {
    char payload[64];
    int len = std::snprintf(payload, sizeof(payload), "T0%cthread:1;%s", signal,
                            swbreak ? "swbreak:;" : "");
    if (len > 0) {
        send_packet(server, payload, (iz)len);
    }
}

static bool read_byte(DebugServer* server, char* out, u32 timeout_ms) {
    if (server->client == OS_SOCKET_INVALID) {
        return false;
    }
    if (!os_socket_wait_readable(server->client, timeout_ms)) {
        return false;
    }
    iz n = os_socket_recv(server->client, out, 1);
    if (n == 1) {
        return true;
    }
    if (n <= 0) {
        os_socket_close(server->client);
        server->client = OS_SOCKET_INVALID;
        server->halted = true;
    }
    return false;
}

static bool receive_packet(DebugServer* server, char* payload, iz cap, iz* len,
                           u32 timeout_ms, bool* interrupt) {
    *len = 0;
    *interrupt = false;
    for (;;) {
        char c = 0;
        if (!read_byte(server, &c, timeout_ms)) {
            return false;
        }
        if ((u8)c == 0x03) {
            *interrupt = true;
            return true;
        }
        if (c == '+' || c == '-' || c == '\r' || c == '\n' || c == 0) {
            continue;
        }
        if (c != '$') {
            continue;
        }
        iz body_len = 0;
        bool have_hash = false;
        while (body_len < cap && read_byte(server, &c, timeout_ms)) {
            if (c == '#') {
                have_hash = true;
                break;
            }
            payload[body_len++] = c;
        }
        if (!have_hash) {
            return false;
        }
        char checksum_text[2] = {};
        if (!read_byte(server, &checksum_text[0], timeout_ms) ||
            !read_byte(server, &checksum_text[1], timeout_ms)) {
            return false;
        }
        u32 expected = parse_hex_u32(checksum_text, 2);
        if (rsp_checksum(payload, body_len) != (u8)expected) {
            if (!server->no_ack) {
                send_all(server, "-", 1);
            }
            continue;
        }
        if (!server->no_ack) {
            send_all(server, "+", 1);
        }
        *len = rsp_unescape(payload, body_len);
        return true;
    }
}

static bool breakpoint_find(DebugServer* server, u32 pc) {
    for (u32 i = 0; i < DEBUG_MAX_BREAKPOINTS; i++) {
        if (server->breakpoints[i].used && server->breakpoints[i].pc == pc) {
            return true;
        }
    }
    return false;
}

static bool breakpoint_add(DebugServer* server, u32 pc) {
    if (breakpoint_find(server, pc)) {
        return true;
    }
    for (u32 i = 0; i < DEBUG_MAX_BREAKPOINTS; i++) {
        if (!server->breakpoints[i].used) {
            server->breakpoints[i] = {pc, true};
            return true;
        }
    }
    return false;
}

static bool breakpoint_remove(DebugServer* server, u32 pc) {
    for (u32 i = 0; i < DEBUG_MAX_BREAKPOINTS; i++) {
        if (server->breakpoints[i].used && server->breakpoints[i].pc == pc) {
            server->breakpoints[i] = {};
            return true;
        }
    }
    return false;
}

static bool read_guest(DebugServer* server, u32 address, u32 len, u8* out) {
    if (debug_state_region_lookup(address, nullptr, nullptr)) {
        return debug_state_read_address(server->state, address, len, out);
    }
    for (u32 i = 0; i < len; i++) {
        server->machine->bus.fault = false;
        out[i] = (u8)bus_read8(&server->machine->bus, address + i);
        if (server->machine->bus.fault) {
            server->machine->bus.fault = false;
            return false;
        }
    }
    return true;
}

static bool write_guest(DebugServer* server, u32 address, u32 len, u8 const* data) {
    DebugRegionInfo const* region = nullptr;
    u32 region_offset = 0;
    if (debug_state_region_lookup(address, &region, &region_offset)) {
        if (!region->is_buffer) {
            return false;
        }
        u8* target = nullptr;
        if (region->base == 0xF0000000u) {
            target = (u8*)server->machine->gpu.vram;
        } else if (region->base == 0xF1000000u) {
            target = server->machine->spu.ram;
        } else if (region->base == 0xF2000000u) {
            target = server->machine->sio0.port[0].card.data;
        } else if (region->base == 0xF2020000u) {
            target = server->machine->sio0.port[1].card.data;
        } else if (region->base == 0xF3000000u) {
            target = (u8*)server->machine->mdec.input;
        } else if (region->base == 0xF4000000u) {
            target = server->machine->mdec.output;
        }
        if (!target || region_offset + len > region->size) {
            return false;
        }
        mem_copy(target + region_offset, data, len);
        return true;
    }
    for (u32 i = 0; i < len; i++) {
        server->machine->bus.fault = false;
        bus_write8(&server->machine->bus, address + i, data[i]);
        if (server->machine->bus.fault) {
            server->machine->bus.fault = false;
            return false;
        }
    }
    return true;
}

static void append_field_value(TextBuffer* text, DebugFieldView const& view) {
    if (view.kind == DebugFieldKind::Excluded) {
        text_appendf(text, " %s excluded=%s", view.path, view.exclusion ? view.exclusion : "?");
        return;
    }
    if (view.kind == DebugFieldKind::Child) {
        text_appendf(text, " %s child=%s", view.path,
                     debug_subsystem_name(view.child).data);
        return;
    }
    if (view.kind == DebugFieldKind::Struct || view.kind == DebugFieldKind::ArrayOfStruct) {
        text_appendf(text, " %s offset=%u size=%u kind=struct count=%u", view.path, view.offset,
                     view.size, view.count);
    } else if (view.kind == DebugFieldKind::Array) {
        text_appendf(text, " %s offset=%u size=%u kind=array count=%u", view.path, view.offset,
                     view.size, view.count);
    } else {
        u64 raw = 0;
        if (view.data && view.size <= sizeof(raw)) {
            mem_copy(&raw, view.data, view.size);
        }
        text_appendf(text, " %s offset=%u size=%u value=0x%llX", view.path, view.offset,
                     view.size, (unsigned long long)raw);
        if (view.decoder != DebugDecoder::None && view.data) {
            debug_state_decode(view.decoder, (u32)raw, [](void* ctx, Str name, Str value) {
                TextBuffer* out = (TextBuffer*)ctx;
                text_appendf(out, " %s=%s", name.data ? name.data : "", value.data ? value.data : "");
            }, text);
        }
    }
    if (view.path_len == 0) {
        text_appendf(text, "\n");
    } else {
        text_appendf(text, "\n");
    }
}

static void field_visitor(void* ctx, DebugFieldView const& view) {
    append_field_value((TextBuffer*)ctx, view);
}

static void send_console(DebugServer* server, Str text) {
    iz offset = 0;
    while (offset < text.len) {
        iz chunk = text.len - offset;
        if (chunk > 512) {
            chunk = 512;
        }
        char payload[1100];
        payload[0] = 'O';
        iz hex_len = rsp_hex_encode(payload + 1, (iz)sizeof(payload) - 1, text.data + offset,
                                    chunk);
        send_packet(server, payload, hex_len + 1);
        offset += chunk;
    }
}

static void monitor_command(DebugServer* server, char* command, iz command_len) {
    TextBuffer text = {server->text, (iz)sizeof(server->text), 0};
    if (command_len >= 2 && command[0] == '"' && command[command_len - 1] == '"') {
        command++;
        command_len -= 2;
    }
    while (command_len > 0 && (command[command_len - 1] == ' ' || command[command_len - 1] == '\n')) {
        command_len--;
    }
    command[command_len] = 0;
    if (str_compare(str_from_cstr(command), "help") == 0) {
        text_append(&text, "commands: fields <path> [--depth N] [--limit N] [--category guest|emulator|host|excluded]\n"
                           "          <subsystem> (machine, bus, cache, cpu, gpu, timers, dma, interrupts, spu, cdrom, mdec, sio0, disc, gte)\n");
        send_console(server, {text.data, text.len});
        send_ok(server);
        return;
    }

    char* tokens[16] = {};
    iz token_count = 0;
    char* cursor = command;
    while (*cursor && token_count < 16) {
        while (*cursor == ' ') {
            cursor++;
        }
        if (!*cursor) {
            break;
        }
        tokens[token_count++] = cursor;
        while (*cursor && *cursor != ' ') {
            cursor++;
        }
        if (*cursor) {
            *cursor++ = 0;
        }
    }

    char const* path = nullptr;
    u32 depth = 1;
    u32 limit = 0;
    DebugFieldCategory category = DebugFieldCategory::Count;
    bool explicit_fields = token_count > 0 && str_compare(str_from_cstr(tokens[0]), "fields") == 0;
    u32 start = explicit_fields ? 1 : 0;
    if (start < (u32)token_count) {
        path = tokens[start++];
        if (str_find(str_from_cstr(path), ".") >= 0) {
            depth = 2;
        }
    }
    for (u32 i = start; i < (u32)token_count; i++) {
        if (str_compare(str_from_cstr(tokens[i]), "--depth") == 0 && i + 1 < (u32)token_count) {
            depth = parse_dec_u32(tokens[++i], (iz)strlen(tokens[i]));
        } else if (str_compare(str_from_cstr(tokens[i]), "--limit") == 0 &&
                   i + 1 < (u32)token_count) {
            limit = parse_dec_u32(tokens[++i], (iz)strlen(tokens[i]));
        } else if (str_compare(str_from_cstr(tokens[i]), "--category") == 0 &&
                   i + 1 < (u32)token_count) {
            Str name = str_from_cstr(tokens[++i]);
            if (name == "guest") {
                category = DebugFieldCategory::Guest;
            } else if (name == "emulator") {
                category = DebugFieldCategory::Emulator;
            } else if (name == "host") {
                category = DebugFieldCategory::Host;
            } else if (name == "excluded") {
                category = DebugFieldCategory::Excluded;
            }
        }
    }

    if (!path) {
        send_console(server, "missing subsystem or path\n");
        send_ok(server);
        return;
    }
    debug_state_list(server->state, str_from_cstr(path), depth, category, limit, field_visitor,
                     &text);
    send_console(server, {text.data, text.len});
    send_ok(server);
}

static void handle_packet(DebugServer* server, char* payload, iz len) {
    if (len == 0) {
        send_empty(server);
        return;
    }
    if (str_starts_with({payload, len}, "qSupported")) {
        static constexpr char SUPPORTED[] =
            "PacketSize=2000;qXfer:features:read+;QStartNoAckMode+;swbreak+;";
        send_packet(server, SUPPORTED, (iz)sizeof(SUPPORTED) - 1);
        return;
    }
    if (str_starts_with({payload, len}, "QStartNoAckMode")) {
        send_ok(server);
        server->no_ack = true;
        return;
    }
    if (str_starts_with({payload, len}, "qHostInfo")) {
        char triple_hex[64] = {};
        char const* triple = "mipsel-unknown-none";
        rsp_hex_encode(triple_hex, (iz)sizeof(triple_hex), triple, (iz)strlen(triple));
        char out[160];
        int n = std::snprintf(out, sizeof(out),
                              "arch:mipsel;triple:%s;endian:little;ptrsize:4;", triple_hex);
        send_packet(server, out, n > 0 ? (iz)n : 0);
        return;
    }
    if (str_starts_with({payload, len}, "qProcessInfo")) {
        char triple_hex[64] = {};
        char const* triple = "mipsel-unknown-none";
        rsp_hex_encode(triple_hex, (iz)sizeof(triple_hex), triple, (iz)strlen(triple));
        char out[180];
        int n = std::snprintf(out, sizeof(out),
                              "pid:1;triple:%s;endian:little;ptrsize:4;", triple_hex);
        send_packet(server, out, n > 0 ? (iz)n : 0);
        return;
    }
    if (str_starts_with({payload, len}, "qXfer:features:read:")) {
        char* annex = payload + 20;
        char* colon = nullptr;
        for (char* p = annex; *p; p++) {
            if (*p == ':') {
                colon = p;
                break;
            }
        }
        if (!colon) {
            send_empty(server);
            return;
        }
        *colon = 0;
        char* range = colon + 1;
        char* comma = nullptr;
        for (char* p = range; *p; p++) {
            if (*p == ',') {
                comma = p;
                break;
            }
        }
        if (!comma) {
            send_empty(server);
            return;
        }
        *comma = 0;
        if (str_compare(str_from_cstr(annex), "target.xml") != 0) {
            send_empty(server);
            return;
        }
        u32 offset = parse_hex_u32(range, (iz)strlen(range));
        u32 count = parse_hex_u32(comma + 1, (iz)strlen(comma + 1));
        char chunk_data[RSP_PACKET_MAX] = {};
        iz chunk = rsp_xfer_chunk(chunk_data, (iz)sizeof(chunk_data), server->xml,
                                  (iz)server->xml_len, offset, count);
        send_packet(server, chunk_data, chunk);
        return;
    }
    if (str_starts_with({payload, len}, "qRegisterInfo")) {
        u32 index = parse_hex_u32(payload + 13, len - 13);
        if (index >= server->reg_count) {
            send_empty(server);
            return;
        }
        RegDef const& reg = server->regs[index];
        char const* set = reg.kind == RegKind::Gpr ? "gpr" :
                          reg.kind == RegKind::Cop0 ? "cop0" :
                          (reg.kind == RegKind::GteData || reg.kind == RegKind::GteCtrl) ? "gte" :
                          "cpu";
        char out[256];
        int n = std::snprintf(out, sizeof(out),
                              "name:%s;bitsize:32;offset:%u;encoding:uint;format:hex;set:%s;",
                              reg.name, index * 4, set);
        if (n > 0) {
            send_packet(server, out, (iz)n);
        }
        return;
    }
    if (str_starts_with({payload, len}, "qfThreadInfo")) {
        send_packet(server, "m1", 2);
        return;
    }
    if (str_starts_with({payload, len}, "qsThreadInfo")) {
        send_packet(server, "l", 1);
        return;
    }
    if (str_starts_with({payload, len}, "qC")) {
        send_packet(server, "QC1", 3);
        return;
    }
    if (str_starts_with({payload, len}, "qAttached")) {
        send_packet(server, "1", 1);
        return;
    }
    if (str_starts_with({payload, len}, "qOffsets")) {
        send_packet(server, "Text=0;Data=0;Bss=0", 19);
        return;
    }
    if (str_starts_with({payload, len}, "qSymbol")) {
        send_ok(server);
        return;
    }
    if (str_starts_with({payload, len}, "qShlibInfoAddr") ||
        str_starts_with({payload, len}, "qTStatus")) {
        send_empty(server);
        return;
    }
    if (payload[0] == '?') {
        send_stop(server, '5', false);
        return;
    }
    if (payload[0] == 'g') {
        char out[DEBUG_REG_COUNT * 8 + 1] = {};
        iz at = 0;
        for (u32 i = 0; i < server->reg_count; i++) {
            u32 value = read_reg(server, server->regs[i]);
            rsp_hex_encode(out + at, 8, &value, 4);
            at += 8;
        }
        send_packet(server, out, at);
        return;
    }
    if (payload[0] == 'G') {
        u8 values[DEBUG_REG_COUNT * 4] = {};
        iz decoded = 0;
        if (!rsp_hex_decode(payload + 1, len - 1, values, (iz)sizeof(values), &decoded) ||
            decoded != DEBUG_REG_COUNT * 4) {
            send_error(server);
            return;
        }
        for (u32 i = 0; i < server->reg_count; i++) {
            u32 value = 0;
            mem_copy(&value, values + i * 4, 4);
            write_reg(server, server->regs[i], value);
        }
        send_ok(server);
        return;
    }
    if (payload[0] == 'p') {
        u32 index = parse_hex_u32(payload + 1, len - 1);
        if (index >= server->reg_count) {
            send_error(server);
            return;
        }
        u32 value = read_reg(server, server->regs[index]);
        char out[8];
        rsp_hex_encode(out, 8, &value, 4);
        send_packet(server, out, 8);
        return;
    }
    if (payload[0] == 'P') {
        char* equals = nullptr;
        for (iz i = 1; i < len; i++) {
            if (payload[i] == '=') {
                equals = payload + i;
                break;
            }
        }
        if (!equals) {
            send_error(server);
            return;
        }
        u32 index = parse_hex_u32(payload + 1, (iz)(equals - (payload + 1)));
        if (index >= server->reg_count) {
            send_error(server);
            return;
        }
        u8 bytes[4] = {};
        iz decoded = 0;
        if (!rsp_hex_decode(equals + 1, (iz)(payload + len - equals - 1), bytes, 4, &decoded) ||
            decoded != 4) {
            send_error(server);
            return;
        }
        u32 value = 0;
        mem_copy(&value, bytes, 4);
        write_reg(server, server->regs[index], value);
        send_ok(server);
        return;
    }
    if (payload[0] == 'm') {
        char* comma = nullptr;
        for (iz i = 1; i < len; i++) {
            if (payload[i] == ',') {
                comma = payload + i;
                break;
            }
        }
        if (!comma) {
            send_error(server);
            return;
        }
        u32 address = parse_hex_u32(payload + 1, (iz)(comma - (payload + 1)));
        u32 count = parse_hex_u32(comma + 1, (iz)(payload + len - comma - 1));
        if (count > 0x1000) {
            send_error(server);
            return;
        }
        DebugRegionInfo const* region = nullptr;
        u32 region_offset = 0;
        if (debug_state_region_lookup(address, &region, &region_offset)) {
            u32 available = region->size - region_offset;
            if (count > available) {
                count = available;
            }
        }
        u8 bytes[0x1000] = {};
        if (!read_guest(server, address, count, bytes)) {
            send_error(server);
            return;
        }
        char out[0x2004];
        iz hex_len = rsp_hex_encode(out, (iz)sizeof(out), bytes, count);
        send_packet(server, out, hex_len);
        return;
    }
    if (payload[0] == 'M' || payload[0] == 'X') {
        char* comma = nullptr;
        for (iz i = 1; i < len; i++) {
            if (payload[i] == ',') {
                comma = payload + i;
                break;
            }
        }
        if (!comma) {
            send_error(server);
            return;
        }
        u32 address = parse_hex_u32(payload + 1, (iz)(comma - (payload + 1)));
        char* colon = nullptr;
        for (char* p = comma + 1; p < payload + len; p++) {
            if (*p == ':') {
                colon = p;
                break;
            }
        }
        if (!colon) {
            send_error(server);
            return;
        }
        u32 count = parse_hex_u32(comma + 1, (iz)(colon - comma - 1));
        u8 bytes[0x1000] = {};
        if (count > (u32)sizeof(bytes)) {
            send_error(server);
            return;
        }
        if (payload[0] == 'M') {
            iz decoded = 0;
            if (!rsp_hex_decode(colon + 1, (iz)(payload + len - colon - 1), bytes,
                                (iz)sizeof(bytes), &decoded) || decoded != count) {
                send_error(server);
                return;
            }
        } else {
            if ((iz)(payload + len - colon - 1) < (iz)count) {
                send_error(server);
                return;
            }
            mem_copy(bytes, colon + 1, count);
        }
        if (write_guest(server, address, count, bytes)) {
            send_ok(server);
        } else {
            send_error(server);
        }
        return;
    }
    if (payload[0] == 'Z' && payload[1] == '0') {
        char* first = nullptr;
        char* second = nullptr;
        for (iz i = 0; i < len; i++) {
            if (payload[i] == ',') {
                if (!first) {
                    first = payload + i;
                } else if (!second) {
                    second = payload + i;
                }
            }
        }
        if (!first) {
            send_error(server);
            return;
        }
        u32 address = parse_hex_u32(first + 1, (iz)(second ? second - first - 1 :
                                                          payload + len - first - 1));
        if (breakpoint_add(server, address)) {
            send_ok(server);
        } else {
            send_error(server);
        }
        return;
    }
    if (payload[0] == 'z' && payload[1] == '0') {
        char* comma = nullptr;
        for (iz i = 0; i < len; i++) {
            if (payload[i] == ',') {
                comma = payload + i;
                break;
            }
        }
        if (comma) {
            u32 address = parse_hex_u32(comma + 1, (iz)(payload + len - comma - 1));
            breakpoint_remove(server, address);
        }
        send_ok(server);
        return;
    }
    if (payload[0] == 'c' || payload[0] == 'C') {
        server->halted = false;
        server->single_step = false;
        server->skip_valid = false;
        return;
    }
    if (payload[0] == 's' || payload[0] == 'S') {
        server->halted = false;
        server->single_step = true;
        server->skip_valid = false;
        return;
    }
    if (payload[0] == 'D') {
        send_ok(server);
        os_socket_close(server->client);
        server->client = OS_SOCKET_INVALID;
        server->halted = server->wait;
        return;
    }
    if (payload[0] == 'k') {
        send_ok(server);
        os_socket_close(server->client);
        server->client = OS_SOCKET_INVALID;
        server->halted = true;
        return;
    }
    if (str_starts_with({payload, len}, "qRcmd,")) {
        u8 command[1024] = {};
        iz decoded = 0;
        if (!rsp_hex_decode(payload + 6, len - 6, command, (iz)sizeof(command) - 1, &decoded)) {
            send_error(server);
            return;
        }
        command[decoded] = 0;
        monitor_command(server, (char*)command, decoded);
        return;
    }
    send_empty(server);
}

DebugServer* debug_server_create(Arena* arena, Machine* machine,
                                 DebugServerConfig const& config) {
    CHECK(arena);
    CHECK(machine);
    DebugServer* server = push_struct(arena, DebugServer);
    server->arena = arena;
    server->machine = machine;
    server->state = debug_state_create(arena, machine);
    parse_address(config.address, server->host, (iz)sizeof(server->host), &server->port);
    server->listener = OS_SOCKET_INVALID;
    server->client = OS_SOCKET_INVALID;
    server->wait = config.wait;
    server->break_at_entry = config.break_at_entry;
    server->halted = config.wait;
    init_registers(server);
    build_xml(server);
    return server;
}

bool debug_server_start(DebugServer* server) {
    CHECK(server);
    if (!os_socket_init()) {
        std::println(stderr, "debug: socket initialization failed");
        return false;
    }
    server->listener = os_socket_listen(server->host, server->port, &server->bound_port);
    if (server->listener == OS_SOCKET_INVALID) {
        std::println(stderr, "debug: could not listen on {}:{}", server->host, server->port);
        return false;
    }
    std::println("debug: listening on {}:{}", server->host, server->bound_port);
    if (server->wait) {
        std::println("debug: waiting for a client");
    }
    std::fflush(stdout);
    return true;
}

void debug_server_destroy(DebugServer* server) {
    if (!server) {
        return;
    }
    if (server->client != OS_SOCKET_INVALID) {
        os_socket_close(server->client);
        server->client = OS_SOCKET_INVALID;
    }
    if (server->listener != OS_SOCKET_INVALID) {
        os_socket_close(server->listener);
        server->listener = OS_SOCKET_INVALID;
    }
}

void debug_server_arm_entry(DebugServer* server, u32 entry) {
    CHECK(server);
    server->break_at_entry = true;
    breakpoint_add(server, entry);
}

void debug_server_arm_ram_entry(DebugServer* server) {
    CHECK(server);
    server->break_at_entry = true;
    server->ram_entry_armed = true;
}

bool debug_server_break_at_entry(DebugServer const* server) {
    CHECK(server);
    return server->break_at_entry;
}

u32 debug_server_port(DebugServer const* server) {
    CHECK(server);
    return server->bound_port;
}

bool debug_server_has_client(DebugServer const* server) {
    CHECK(server);
    return server->client != OS_SOCKET_INVALID;
}

u32 debug_server_register_count() { return DEBUG_REG_COUNT; }

char const* debug_server_register_name(DebugServer const* server, u32 index) {
    CHECK(server);
    return index < server->reg_count ? server->regs[index].name : nullptr;
}

u32 debug_server_register_offset(u32 index) {
    return index < DEBUG_REG_COUNT ? index * 4u : 0xFFFFFFFFu;
}

char const* debug_server_target_xml(DebugServer const* server, u32* len) {
    CHECK(server);
    if (len) {
        *len = server->xml_len;
    }
    return server->xml;
}

bool debug_server_should_step(DebugServer* server) {
    CHECK(server);
    if (server->listener == OS_SOCKET_INVALID) {
        return false;
    }

    if (server->client == OS_SOCKET_INVALID) {
        OsSocket client = os_socket_accept(server->listener, server->halted ? 50 : 0);
        if (client != OS_SOCKET_INVALID) {
            server->client = client;
            server->halted = true;
        } else if (server->halted) {
            return false;
        }
        // No client yet: keep checking breakpoints while the machine runs so
        // --break-at-entry can stop before a client attaches.
    }

    if (server->halted) {
        if (os_socket_wait_readable(server->listener, 0)) {
            OsSocket extra = os_socket_accept(server->listener, 0);
            if (extra != OS_SOCKET_INVALID) {
                os_socket_close(extra);
            }
        }
        char payload[RSP_PACKET_MAX] = {};
        iz len = 0;
        bool interrupt = false;
        if (receive_packet(server, payload, (iz)sizeof(payload), &len, 50, &interrupt)) {
            if (interrupt) {
                send_stop(server, '2', false);
            } else if (len > 0) {
                handle_packet(server, payload, len);
            }
        }
        return !server->halted;
    }

    if (server->ram_entry_armed && server->machine->cpu.pc >= 0x80000000u &&
        server->machine->cpu.pc < 0x80200000u) {
        server->ram_entry_armed = false;
        server->halted = true;
        send_stop(server, '5', false);
        return false;
    }

    if (server->skip_valid && server->skip_pc == server->machine->cpu.pc) {
        server->skip_valid = false;
    } else if (breakpoint_find(server, server->machine->cpu.pc)) {
        server->halted = true;
        server->skip_valid = true;
        server->skip_pc = server->machine->cpu.pc;
        send_stop(server, '5', true);
        return false;
    }

    if (os_socket_wait_readable(server->client, 0)) {
        char payload[RSP_PACKET_MAX] = {};
        iz len = 0;
        bool interrupt = false;
        if (receive_packet(server, payload, (iz)sizeof(payload), &len, 0, &interrupt)) {
            if (interrupt) {
                server->halted = true;
                send_stop(server, '2', false);
                return false;
            }
            if (len > 0) {
                handle_packet(server, payload, len);
            }
        }
    }
    if (os_socket_wait_readable(server->listener, 0)) {
        OsSocket extra = os_socket_accept(server->listener, 0);
        if (extra != OS_SOCKET_INVALID) {
            os_socket_close(extra);
        }
    }
    return !server->halted;
}

void debug_server_after_step(DebugServer* server) {
    CHECK(server);
    debug_state_invalidate(server->state);
    if (server->single_step && !server->halted) {
        server->single_step = false;
        server->halted = true;
        send_stop(server, '5', false);
    }
}
