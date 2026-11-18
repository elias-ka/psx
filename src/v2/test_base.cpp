#include "base.h"
#include "machine.h"

#include <cstdlib>
#include <print>

static void check(bool condition, char const* message) {
    if (!condition) {
        std::println(stderr, "FAIL: {}", message);
        std::abort();
    }
}

static void test_str() {
    Str s = "hello world";
    check(s.len == 11, "literal length");
    check(s == "hello world", "equality");
    check(s != "hello", "inequality");
    check(str_starts_with(s, "hello"), "starts_with");
    check(str_ends_with(s, "world"), "ends_with");
    check(str_find(s, "lo wo") == 3, "find");
    check(str_find(s, "nope") == -1, "find missing");
    check(str_find("", "") == 0, "find empty");
    check(str_contains(s, "world"), "contains");

    Str trimmed = str_trim("  \t hi \r\n");
    check(trimmed == "hi", "trim");

    Cut c = str_cut("a=b", '=');
    check(c.ok && c.head == "a" && c.tail == "b", "cut");
    Cut no_cut = str_cut("abc", '=');
    check(!no_cut.ok && no_cut.head == "abc" && no_cut.tail == "", "cut missing");

    check(str_equal_fold("HeLLo", "hello"), "case-folded equality");
    check(!str_equal_fold("hello", "hell"), "case-folded length");
    check(str_compare("a", "b") < 0, "compare less");
    check(str_compare("abc", "abc") == 0, "compare equal");
    check(str_compare("abcd", "abc") > 0, "compare greater");

    check(str_from_cstr(nullptr).len == 0, "null cstr");
    check(str_from_cstr("abc") == "abc", "cstr length");
}

static void test_arena() {
    Arena* a = arena_create(8 << 20, 64 << 10);
    check(a != nullptr, "arena create");
    check(a->cap >= (8 << 20) - ARENA_HEADER_OFFSET, "arena capacity");
    check(arena_pos(a) == 0, "initial position");

    u8* aligned = (u8*)arena_push(a, 1, 64);
    check(((uz)aligned & 63) == 0, "pointer alignment");
    check(arena_pos(a) >= 1, "position after push");

    u32* values = push_array(a, u32, 1024);
    for (iz i = 0; i < 1024; i++) {
        check(values[i] == 0, "zeroed array");
    }
    for (iz i = 0; i < 1024; i++) {
        values[i] = (u32)i;
    }
    for (iz i = 0; i < 1024; i++) {
        check(values[i] == (u32)i, "array write");
    }

    // Force several commit grains.
    iz big_len = 1 << 20;
    u8* big = push_bytes(a, big_len);
    check(big != nullptr, "large push");
    mem_set(big, 0xAB, big_len);
    check(big[0] == 0xAB && big[big_len - 1] == 0xAB, "committed memory writable");
    check(a->committed <= a->cap, "committed capacity");

    iz pos = arena_pos(a);
    {
        ScratchGuard guard{a};
        push_array(a, u64, 4096);
        check(arena_pos(a) > pos, "scratch allocation");
    }
    check(arena_pos(a) == pos, "scratch restore");

    Str cloned = str_clone(a, "cloned");
    check(cloned == "cloned", "clone");

    Str joined = str_join(a, "dir", "file");
    check(joined == "dir/file", "join");

    Str concatenated = str_concat(a, "foo", "bar");
    check(concatenated == "foobar", "concat");

    char* cstr = str_to_cstr(a, "abc");
    check(cstr[0] == 'a' && cstr[2] == 'c' && cstr[3] == 0, "to cstr");

    arena_clear(a);
    check(arena_pos(a) == 0, "clear");

    // Small reservation clamps to at least two pages.
    Arena* small = arena_create(0);
    check(small->cap > 0, "small arena");
    u8* small_bytes = push_bytes(small, 4096);
    mem_set(small_bytes, 0x5A, 4096);
    check(small_bytes[4095] == 0x5A, "small arena write");
    arena_destroy(small);

    // Commit grains need not be powers of two.
    iz page = os_page_size();
    Arena* odd_grain = arena_create(1 << 20, page * 3);
    u8* odd_bytes = push_bytes(odd_grain, page * 4);
    mem_set(odd_bytes, 0x3C, page * 4);
    check(odd_bytes[page * 4 - 1] == 0x3C, "non-power-of-two grain");
    arena_destroy(odd_grain);

    arena_destroy(a);
}

static void test_sio0_registers() {
    Arena* arena = arena_create(64 << 20);
    Machine* machine = machine_create(arena, MachineConfig{});

    bus_write16(&machine->bus, 0x1F801048, 0x000D);
    check(bus_read16(&machine->bus, 0x1F801048) == 0x000D, "sio0 mode round trip");

    bus_write16(&machine->bus, 0x1F80104A, 0x1003);
    check(bus_read16(&machine->bus, 0x1F80104A) == 0x1003, "sio0 ctrl round trip");

    bus_write16(&machine->bus, 0x1F80104E, 0x0088);
    check(bus_read16(&machine->bus, 0x1F80104E) == 0x0088, "sio0 baud round trip");

    // A byte store to DR is one data byte and starts a transfer.
    bus_write8(&machine->bus, 0x1F801040, 0x42);
    check(machine->sio0.transfer_active, "sio0 byte starts a transfer");
    check(machine->sio0.pending_byte == 0x42, "sio0 byte reaches the engine");
    check((bus_read16(&machine->bus, 0x1F801044) & SIO0_STAT_TX_READY) != 0,
          "sio0 reports tx ready");

    // CTRL.6 restores the power-on register values and aborts the transfer.
    bus_write16(&machine->bus, 0x1F80104A, 0x0040);
    check(bus_read16(&machine->bus, 0x1F801048) == 0, "sio0 mode reset");
    check(bus_read16(&machine->bus, 0x1F80104A) == 0, "sio0 ctrl reset");
    check(bus_read16(&machine->bus, 0x1F80104E) == 0, "sio0 baud reset");
    check(!machine->sio0.transfer_active, "sio0 reset aborts the transfer");

    arena_destroy(arena);
}

static void test_memory_card_format() {
    Arena* arena = arena_create(1 << 20);
    u8* data = push_array(arena, u8, MEMORY_CARD_SIZE);
    memory_card_format(data);

    check(data[0] == 'M' && data[1] == 'C', "card header");
    check(data[MEMORY_CARD_SECTOR_SIZE - 1] == 0x0E, "empty card checksum");
    check(data[MEMORY_CARD_SECTOR_SIZE - 1] == memory_card_frame_checksum(data),
          "header checksum");

    for (u32 i = 1; i < 16; i++) {
        u8* frame = data + (iz)i * MEMORY_CARD_SECTOR_SIZE;
        check(frame[0] == 0xA0, "free directory state");
        check(frame[MEMORY_CARD_SECTOR_SIZE - 1] == memory_card_frame_checksum(frame),
              "directory checksum");
    }
    for (u32 i = 16; i < 36; i++) {
        u8* frame = data + (iz)i * MEMORY_CARD_SECTOR_SIZE;
        check(frame[0] == 0xFF && frame[3] == 0xFF, "empty broken-sector entry");
        check(frame[MEMORY_CARD_SECTOR_SIZE - 1] == memory_card_frame_checksum(frame),
              "broken-sector checksum");
    }

    arena_destroy(arena);
}

static void card_write_packet(MemoryCard* card, u16 address, u8 const* data, u8 checksum) {
    memory_card_receive(card, MEMORY_CARD_ADDRESS);
    memory_card_receive(card, 'W');
    memory_card_receive(card, 0x00);
    memory_card_receive(card, 0x00);
    memory_card_receive(card, (u8)(address >> 8));
    memory_card_receive(card, (u8)address);
    for (u32 i = 0; i < MEMORY_CARD_SECTOR_SIZE; i++) {
        memory_card_receive(card, data[i]);
    }
    memory_card_receive(card, checksum);
}

static void card_read_packet(MemoryCard* card, u16 address, u8* out) {
    memory_card_receive(card, MEMORY_CARD_ADDRESS);
    memory_card_receive(card, 'R');
    memory_card_receive(card, 0x00);
    memory_card_receive(card, 0x00);
    memory_card_receive(card, (u8)(address >> 8));
    memory_card_receive(card, (u8)address);
    // Acknowledge 1, acknowledge 2, confirmed address MSB/LSB.
    memory_card_receive(card, 0x00);
    memory_card_receive(card, 0x00);
    memory_card_receive(card, 0x00);
    memory_card_receive(card, 0x00);
    for (u32 i = 0; i < MEMORY_CARD_SECTOR_SIZE; i++) {
        out[i] = card->tx;
        memory_card_receive(card, 0x00);
    }
    check(card->tx == card->checksum, "read checksum");
    memory_card_receive(card, 0x00);
    check(card->tx == 0x47, "read end byte");
    memory_card_receive(card, 0x00);
    check(!card->ack, "read ends without ack");
}

static void test_memory_card_protocol() {
    Arena* arena = arena_create(1 << 20);
    MemoryCard card{};
    card.data = push_array(arena, u8, MEMORY_CARD_SIZE);
    card.flag = 0x08;
    memory_card_format(card.data);
    memory_card_reset_protocol(&card);

    // Address selection reports the flag and requests the command byte.
    check(memory_card_receive(&card, MEMORY_CARD_ADDRESS), "card address");
    check(card.tx == 0x08, "flag before write");
    check(card.ack, "card acks the address");

    // Get ID.
    memory_card_receive(&card, 'S');
    u8 const id_replies[8] = {0x5A, 0x5D, 0x5C, 0x5D, 0x04, 0x00, 0x00, 0x80};
    for (u32 i = 0; i < 8; i++) {
        check(card.tx == id_replies[i], "id reply");
        memory_card_receive(&card, 0x00);
    }
    check(!card.ack, "id ends without ack");

    // Write sector 1 and verify the image changed.
    u8 sector[MEMORY_CARD_SECTOR_SIZE];
    for (u32 i = 0; i < MEMORY_CARD_SECTOR_SIZE; i++) {
        sector[i] = (u8)i;
    }
    u16 const address = 1;
    u8 checksum = (u8)(address >> 8) ^ (u8)address;
    for (u32 i = 0; i < MEMORY_CARD_SECTOR_SIZE; i++) {
        checksum ^= sector[i];
    }

    memory_card_reset_protocol(&card);
    card_write_packet(&card, address, sector, checksum);
    check(card.tx == 0x5C, "write acknowledge 1");
    memory_card_receive(&card, 0x00);
    check(card.tx == 0x5D, "write acknowledge 2");
    memory_card_receive(&card, 0x00);
    check(card.tx == 0x47, "write good end byte");
    memory_card_receive(&card, 0x00);
    check(!card.ack, "write ends without ack");
    check(std::memcmp(card.data + (iz)address * MEMORY_CARD_SECTOR_SIZE, sector,
                      MEMORY_CARD_SECTOR_SIZE) == 0,
          "write stored the sector");
    check(card.flag == 0x00, "flag clears after a write");

    // Read it back.
    u8 readback[MEMORY_CARD_SECTOR_SIZE] = {};
    memory_card_reset_protocol(&card);
    card_read_packet(&card, address, readback);
    check(std::memcmp(readback, sector, MEMORY_CARD_SECTOR_SIZE) == 0,
          "read returned the written sector");

    // A bad checksum leaves the sector unchanged.
    u8 before[MEMORY_CARD_SECTOR_SIZE];
    mem_copy(before, card.data + (iz)address * MEMORY_CARD_SECTOR_SIZE, MEMORY_CARD_SECTOR_SIZE);
    u8 bad_sector[MEMORY_CARD_SECTOR_SIZE];
    mem_copy(bad_sector, sector, MEMORY_CARD_SECTOR_SIZE);
    bad_sector[0] ^= 0xFF;

    memory_card_reset_protocol(&card);
    card_write_packet(&card, address, bad_sector, checksum);
    memory_card_receive(&card, 0x00);
    memory_card_receive(&card, 0x00);
    check(card.tx == 0x4E, "bad checksum end byte");
    check(std::memcmp(card.data + (iz)address * MEMORY_CARD_SECTOR_SIZE, before,
                      MEMORY_CARD_SECTOR_SIZE) == 0,
          "bad checksum leaves the sector unchanged");

    // An out-of-range sector reports FFFFh and aborts.
    memory_card_reset_protocol(&card);
    memory_card_receive(&card, MEMORY_CARD_ADDRESS);
    memory_card_receive(&card, 'R');
    memory_card_receive(&card, 0x00);
    memory_card_receive(&card, 0x00);
    memory_card_receive(&card, 0x04);
    memory_card_receive(&card, 0x00);
    check(card.tx == 0x5C, "invalid sector acknowledge 1");
    memory_card_receive(&card, 0x00);
    check(card.tx == 0x5D, "invalid sector acknowledge 2");
    memory_card_receive(&card, 0x00);
    check(card.tx == 0xFF, "invalid confirmed address MSB");
    memory_card_receive(&card, 0x00);
    check(card.tx == 0xFF, "invalid confirmed address LSB");
    memory_card_receive(&card, 0x00);
    check(!card.ack, "invalid sector aborts");

    // A packet reset clears protocol state but keeps the card image.
    memory_card_reset_protocol(&card);
    check(std::memcmp(card.data + (iz)address * MEMORY_CARD_SECTOR_SIZE, sector,
                      MEMORY_CARD_SECTOR_SIZE) == 0,
          "protocol reset preserves the card image");

    arena_destroy(arena);
}

int main() {
    test_str();
    test_arena();
    test_sio0_registers();
    test_memory_card_format();
    test_memory_card_protocol();
    std::println("psx2_base: ok");
    return 0;
}
