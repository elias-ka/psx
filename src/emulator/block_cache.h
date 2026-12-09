#pragma once

#include "base.h"
#include "execution_stats.h"

struct Bus;

// Straight-line instruction blocks decoded from main RAM. The block runner
// keeps the per-instruction architectural semantics of `cpu_step`; only the
// fetch and decode are cached. ps1_docs/cpu/cpuspecifications.md
enum : u32 {
    BLOCK_CACHE_BLOCKS = 16384,
    BLOCK_MAX_OPS = 24,
    BLOCK_NO_SLOT = 0xFF,
    // Compile a block once it has run this many times. Cold exception and
    // one-shot paths stay on the interpreter.
    BLOCK_JIT_HOT_THRESHOLD = 4,
};

enum class BlockOp : u8 {
    Illegal,
    Nop,
    Sll,
    Srl,
    Sra,
    Sllv,
    Srlv,
    Srav,
    Jr,
    Jalr,
    Syscall,
    Break,
    Mfhi,
    Mthi,
    Mflo,
    Mtlo,
    Mult,
    Multu,
    Div,
    Divu,
    Add,
    Addu,
    Sub,
    Subu,
    And,
    Or,
    Xor,
    Nor,
    Slt,
    Sltu,
    Regimm,
    J,
    Jal,
    Beq,
    Bne,
    Blez,
    Bgtz,
    Addi,
    Addiu,
    Slti,
    Sltiu,
    Andi,
    Ori,
    Xori,
    Lui,
    Cop0,
    Cop1,
    Cop2,
    Cop3,
    Bc2,
    Lb,
    Lh,
    Lwl,
    Lw,
    Lbu,
    Lhu,
    Lwr,
    Sb,
    Sh,
    Swl,
    Sw,
    Swr,
    Lwc0,
    Lwc1,
    Lwc2,
    Lwc3,
    Swc0,
    Swc1,
    Swc2,
    Swc3,
};

enum : u8 {
    BLOCK_OP_DELAY_SLOT = 1u << 0,
    BLOCK_OP_STORE = 1u << 1,
    BLOCK_OP_LOADS = 1u << 2,
    BLOCK_OP_CAN_FAULT = 1u << 3,
    // The op is a delay slot whose taken branch leaves the extended block.
    BLOCK_OP_SIDE_EXIT = 1u << 4,
    // The block runner can execute this op with BlockState bookkeeping alone.
    BLOCK_OP_LOCAL = 1u << 5,
};

constexpr bool block_op_is_local(u8 id) {
    // BlockOp ids 0..63. The mask is the local set: Nop, the register and
    // immediate ALU ops, and the branch/jump ops handled by BlockState.
    constexpr u64 LOCAL_LOW = 0x001FDFFFA003FEull;
    return id < 64 && ((LOCAL_LOW >> id) & 1u) != 0;
}

// How a load's result reaches its destination, decided from the successor.
enum : u8 {
    BLOCK_LOAD_DELAYED = 0,
    BLOCK_LOAD_IMMEDIATE = 1,
    BLOCK_LOAD_CANCEL = 2,
};

struct CachedOp {
    u32 aux;   // sign-extended imm, absolute target, or GTE command
    u32 reads; // bit mask of guest registers read by this op
    u8 id;     // BlockOp
    u8 rs;
    u8 rt;
    u8 rd;
    u8 sa;
    u8 funct;
    u8 writes_reg; // 0..31, or 32 for none
    u8 flags;
    u8 fetch_cycles;
    u8 load_mode;
};

// State of the optional host-code backend for one cached block. The block
// interpreter remains the fallback whenever this is not `Compiled`.
enum class JitState : u8 {
    None,
    Pending,
    Compiled,
    Rejected,
};

struct CachedBlock {
    u32 pc;
    u32 generation;
    u32 map_generation;
    u8 count;
    u8 slot_index;
    u8 side_exit_count;
    u8 trace; // built with the extended fall-through policy
    CachedOp ops[BLOCK_MAX_OPS];
    u32 words[BLOCK_MAX_OPS]; // paranoid verification and flush revalidation

    // Optional JIT code. `jit_entry` is null until the block is compiled and
    // is the full entry used by the runner and the differential tests.
    // `jit_chain_entry` skips the root register frame and is used only from
    // generated block ends. `hot` counts executions before compilation.
    void* jit_entry;
    void* jit_chain_entry;
    // RX base of this block's compiled span in the backend registry, or null.
    // Stable across registry compaction; used to retire the span on eviction.
    void* jit_span_rx;
    // Last resolved successor for the block-end fast path. The tag is checked
    // by generated code so a reused block slot cannot be entered.
    u32 jit_next_pc;
    CachedBlock* jit_next_block;
    u16 hot;
    JitState jit_state;
    u8 jit_pad[1];
};

// Host-code backend over CachedBlock. The core owns only this table pointer;
// the JIT library fills it in. A null `CodeCache::jit` means the JIT is off.
struct JitBackend {
    void* ctx;
    void* (*compile)(void* ctx, Bus* bus, CachedBlock* block);
    void (*flush)(void* ctx);
    // Binds the running machine for fault recovery on this thread.
    void (*bind)(void* ctx, Bus* bus);
    void (*unbind)(void* ctx);
    // Clears the guest PCs that faulted under the previous mapping.
    void (*clear_slow)(void* ctx);
    // Marks the span at `span_rx` retired after its block was evicted. Memory
    // is released only at the next run-entry reclaim, where no JIT code runs.
    void (*retire)(void* ctx, void* span_rx);
    // Releases retired spans and compacts the registries. No-op when nothing
    // is retired; called between runs, before binding.
    void (*reclaim)(void* ctx);
};

struct CodeCache {
    CachedBlock* blocks;
    u32 block_count;
    bool paranoid;
    bool enabled; // false runs the single-step path inside the scheduler
    // Opt-in extended blocks: follow the fall-through of a safe conditional
    // branch and turn the taken path into a side exit.
    bool trace;
    // Debug/benchmark switch: keep compiled blocks but return to the runner at
    // every block boundary instead of chaining.
    bool no_chain;
    JitBackend* jit;

    // JIT bookkeeping shared with chained blocks. `jit_generation` retires all
    // compiled spans when the bus mapping or guest flush changes; the watch
    // list lets the chain resolver refuse an observation PC.
    u32 jit_generation;
    u32 jit_map_generation;
    u32 const* jit_watch_pc;
    iz jit_watch_count;

    // Optional execution-tier attribution. Null on normal runs.
    ExecutionStats* stats;
};

void code_cache_init(CodeCache* cache, Arena* arena);
CachedBlock* code_cache_lookup(CodeCache* cache, Bus* bus, u32 pc, u32 const* watch_pc,
                               iz watch_count);

// True when the cached block's instruction words still match guest RAM.
bool code_cache_words_match(CachedBlock const* block, Bus* bus);
