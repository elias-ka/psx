#include "rsp.h"

static constexpr char HEX_DIGITS[] = "0123456789abcdef";

static s32 hex_value(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

u8 rsp_checksum(char const* data, iz len) {
    u32 sum = 0;
    for (iz i = 0; i < len; i++) {
        sum += (u8)data[i];
    }
    return (u8)(sum & 0xFFu);
}

void rsp_set_no_ack(RspCodec* codec, bool no_ack) {
    CHECK(codec);
    codec->no_ack = no_ack;
}

bool rsp_ack_required(RspCodec const* codec) {
    CHECK(codec);
    return !codec->no_ack;
}

iz rsp_encode_packet(char* out, iz cap, char const* payload, iz len) {
    CHECK(out);
    CHECK(payload || len == 0);
    if (len < 0 || cap < len + 4) {
        return 0;
    }
    iz at = 0;
    out[at++] = '$';
    if (len > 0) {
        mem_copy(out + at, payload, len);
        at += len;
    }
    out[at++] = '#';
    u8 checksum = rsp_checksum(payload, len);
    out[at++] = HEX_DIGITS[checksum >> 4];
    out[at++] = HEX_DIGITS[checksum & 0xFu];
    return at;
}

bool rsp_decode_packet(char const* data, iz len, char* out, iz cap, iz* out_len) {
    CHECK(data);
    CHECK(out);
    CHECK(out_len);
    *out_len = 0;
    if (len < 4 || data[0] != '$' || data[len - 3] != '#') {
        return false;
    }
    s32 high = hex_value(data[len - 2]);
    s32 low = hex_value(data[len - 1]);
    if (high < 0 || low < 0) {
        return false;
    }
    u8 expected = (u8)((u32)high << 4 | (u32)low);
    if (rsp_checksum(data + 1, len - 4) != expected) {
        return false;
    }
    iz payload_len = len - 4;
    if (payload_len > cap) {
        return false;
    }
    if (payload_len > 0) {
        mem_copy(out, data + 1, payload_len);
    }
    *out_len = rsp_unescape(out, payload_len);
    return true;
}

iz rsp_hex_encode(char* out, iz cap, void const* data, iz len) {
    CHECK(out);
    CHECK(data || len == 0);
    if (len < 0 || len * 2 > cap) {
        return 0;
    }
    u8 const* bytes = (u8 const*)data;
    for (iz i = 0; i < len; i++) {
        out[i * 2] = HEX_DIGITS[bytes[i] >> 4];
        out[i * 2 + 1] = HEX_DIGITS[bytes[i] & 0xFu];
    }
    return len * 2;
}

bool rsp_hex_decode(char const* text, iz len, void* out, iz cap, iz* out_len) {
    CHECK(text);
    CHECK(out);
    CHECK(out_len);
    *out_len = 0;
    if (len < 0 || (len & 1) != 0 || len / 2 > cap) {
        return false;
    }
    u8* bytes = (u8*)out;
    for (iz i = 0; i < len; i += 2) {
        s32 high = hex_value(text[i]);
        s32 low = hex_value(text[i + 1]);
        if (high < 0 || low < 0) {
            return false;
        }
        bytes[i / 2] = (u8)((u32)high << 4 | (u32)low);
    }
    *out_len = len / 2;
    return true;
}

iz rsp_unescape(char* data, iz len) {
    CHECK(data || len == 0);
    iz read = 0;
    iz write = 0;
    while (read < len) {
        char c = data[read++];
        if (c == '}' && read < len) {
            data[write++] = (char)(data[read++] ^ 0x20);
        } else {
            data[write++] = c;
        }
    }
    return write;
}

iz rsp_xfer_chunk(char* out, iz cap, char const* data, iz len, u32 offset, u32 count) {
    CHECK(out);
    CHECK(data || len == 0);
    if (offset > (u32)len || cap < 2) {
        return 0;
    }
    u32 remaining = (u32)len - offset;
    u32 take = remaining < count ? remaining : count;
    if ((iz)take + 1 > cap) {
        take = (u32)(cap - 1);
    }
    out[0] = remaining > take ? 'm' : 'l';
    if (take > 0) {
        mem_copy(out + 1, data + offset, (iz)take);
    }
    return (iz)take + 1;
}
