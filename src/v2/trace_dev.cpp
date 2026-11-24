#include "trace_dev.h"

#include <print>

static bool trace_active(TraceDev const* trace, u32 field) {
    return trace && trace->file && !trace->finished && field == trace->field;
}

bool trace_dev_open(TraceDev* trace, char const* path, u32 field) {
    CHECK(trace);
    CHECK(path);
    trace->file = std::fopen(path, "w");
    if (!trace->file) {
        return false;
    }
    trace->field = field;
    // Header line: the fields are fixed-width so the log stays readable and
    // still parses with a split.
    std::fprintf(trace->file, "# trace-dev field=%u format: field cycle pc r|w region offset value\n",
                 field);
    return true;
}

void trace_dev_access(TraceDev* trace, u32 field, u64 cycle, u32 pc, char const* region,
                      u32 offset, bool write, u32 value) {
    if (!trace_active(trace, field)) {
        return;
    }
    if (trace->lines >= TRACE_DEV_MAX_LINES) {
        trace->cap_hit = true;
        return;
    }
    trace->lines++;
    std::fprintf(trace->file, "%u %llu %08X %c %s %03X %08X\n", trace->field,
                 (unsigned long long)cycle, pc, write ? 'w' : 'r', region, offset, value);
}

static void pc_record(TraceDev* trace, u32 pc) {
    u32 const mask = TRACE_DEV_PC_SLOTS - 1;
    u32 index = ((pc >> 2) * 2654435761u) & mask;
    for (u32 probe = 0; probe < TRACE_DEV_PC_SLOTS; probe++) {
        TraceDevPcEntry* entry = &trace->pc_table[index];
        if (entry->count == 0) {
            entry->pc = pc;
            entry->count = 1;
            trace->pc_entries++;
            return;
        }
        if (entry->pc == pc) {
            entry->count++;
            return;
        }
        index = (index + 1) & mask;
    }
    trace->pc_dropped++;
}

void trace_dev_sample(TraceDev* trace, u32 field, u32 pc) {
    if (!trace_active(trace, field)) {
        return;
    }
    trace->samples++;
    pc_record(trace, pc);
    trace->last_pc[trace->last_head] = pc;
    trace->last_head = (trace->last_head + 1) % TRACE_DEV_LAST_PCS;
    if (trace->last_count < TRACE_DEV_LAST_PCS) {
        trace->last_count++;
    }
}

void trace_dev_field_end(TraceDev* trace) {
    if (!trace || !trace->file || trace->finished) {
        return;
    }
    trace->finished = true;

    std::fprintf(trace->file,
                 "# field-end field=%u lines=%u cap=%s distinct_pcs=%u samples=%llu dropped_pcs=%u\n",
                 trace->field, trace->lines, trace->cap_hit ? "hit" : "no", trace->pc_entries,
                 (unsigned long long)trace->samples, trace->pc_dropped);

    // Keep the hottest 16 distinct PCs, ordered by count then address. The
    // table is small so a linear scan with insertion is enough.
    u32 top_pc[TRACE_DEV_TOP_PCS] = {};
    u32 top_count[TRACE_DEV_TOP_PCS] = {};
    u32 top_n = 0;
    for (iz i = 0; i < (iz)TRACE_DEV_PC_SLOTS; i++) {
        TraceDevPcEntry const* entry = &trace->pc_table[i];
        if (entry->count == 0) {
            continue;
        }
        u32 pos = 0;
        while (pos < top_n && (top_count[pos] > entry->count ||
                               (top_count[pos] == entry->count && top_pc[pos] < entry->pc))) {
            pos++;
        }
        if (pos >= TRACE_DEV_TOP_PCS) {
            continue;
        }
        u32 limit = top_n < TRACE_DEV_TOP_PCS ? top_n : TRACE_DEV_TOP_PCS - 1;
        for (u32 j = limit; j > pos; j--) {
            top_pc[j] = top_pc[j - 1];
            top_count[j] = top_count[j - 1];
        }
        top_pc[pos] = entry->pc;
        top_count[pos] = entry->count;
        if (top_n < TRACE_DEV_TOP_PCS) {
            top_n++;
        }
    }

    std::fprintf(trace->file, "# top-pcs %u\n", top_n);
    for (u32 i = 0; i < top_n; i++) {
        std::fprintf(trace->file, "%08X %u\n", top_pc[i], top_count[i]);
    }

    u32 const start = trace->last_count < TRACE_DEV_LAST_PCS ? 0 : trace->last_head;
    std::fprintf(trace->file, "# last-pcs %u\n", trace->last_count);
    for (u32 i = 0; i < trace->last_count; i++) {
        std::fprintf(trace->file, "%08X\n",
                     trace->last_pc[(start + i) % TRACE_DEV_LAST_PCS]);
    }
    std::fflush(trace->file);
}

void trace_dev_close(TraceDev* trace) {
    if (!trace) {
        return;
    }
    trace_dev_field_end(trace);
    if (trace->file) {
        std::fclose(trace->file);
        trace->file = nullptr;
    }
    if (trace->field || trace->lines || trace->samples) {
        std::println(
            "trace-dev: field {} lines={} distinct_pcs={} samples={} cap_hit={} dropped_pcs={}",
            trace->field, trace->lines, trace->pc_entries, trace->samples, trace->cap_hit,
            trace->pc_dropped);
    }
}
