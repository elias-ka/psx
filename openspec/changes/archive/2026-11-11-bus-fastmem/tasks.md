# Tasks

Hardware behavior is validated with the test ROMs; per `AGENTS.md` there are no
bus unit tests. Every group builds `psx2 psx2_test psx2_test_cpu
psx2_test_peterlemon` and runs the PeterLemon suite.

## 1. Page table scaffolding

- [x] 1.1 Add `BUS_PAGE_SHIFT` / `BUS_PAGE_SIZE` / `BUS_PAGE_COUNT` constants, the
      `read_page` / `write_page` / `discard_page` fields on `Bus`, and give
      `bus_init` an `Arena*` parameter. Allocate and zero both tables and the
      64 KB discard page from the persistent arena in `machine_create`. Verify:
      target `psx2 psx2_test psx2_test_cpu psx2_test_peterlemon` builds and
      `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`
      still passes.
- [x] 1.2 Implement `bus_rebuild_pages(Bus*)`: clear both tables, then map RAM
      (respecting `ram_mirror_size`), the RAM mirror, BIOS, the BIOS mirror when
      enabled, and the BIOS write discard pages; leave the scratchpad, I/O,
      KSEG2, and out-of-range pages null. Call it at the end of `bus_init`, from
      `bus_register`, and from both mirror setters. Verify: a `DCHECK` in the
      rebuild confirms a RAM page is non-null, an I/O page is null, and the
      KSEG1 scratchpad page is null; PeterLemon suite passes.

## 2. Fast read path

- [x] 2.1 Split the read path into `template <u32 Width> bus_read` (table lookup,
      typed dereference) and `template <u32 Width> bus_read_slow` (regions,
      `0xFFFE0130` cache control, scratchpad offset check, bus fault). Route
      `bus_read8/16/32` through the template. Verify: PeterLemon suite passes
      and `psx2_test_cpu` reports its TTY results unchanged.
- [x] 2.2 Add `bus_fetch32` that uses the read table and calls the slow path with
      an instruction-fetch marker; move the SPU/DMA fetchable rule from
      `bus_is_fetchable` into the fetch slow path; delete `bus_is_fetchable` and
      switch `cpu_step` to `bus_fetch32`. Verify: PeterLemon suite passes and a
      fetch from the scratchpad still raises an instruction bus error in the
      existing test ROM coverage.
- [x] 2.3 Document in `bus.h` that typed dereferences rely on the CPU's
      alignment check and on little-endian hosts, and add a `DCHECK` guarding
      the alignment assumption in the fast path. Verify: the build is warning
      free and PeterLemon passes with `DCHECK`s enabled.

## 3. Fast write path and queue removal

- [x] 3.1 Add `template <u32 Width> bus_write` with a table lookup, a typed store
      to the mapped page, and a no-op store to `discard_page` for BIOS. Verify:
      PeterLemon suite passes and a ROM that writes then reads the same address
      observes the value.
- [x] 3.2 Delete `WriteQueueEntry`, `write_queue`, `write_queue_count`,
      `bus_flush_write_queue`, `enqueue_write`, `flush_queue`, the queue flush
      calls in `bus_read` / `bus_write`, and the queue reset in `bus_reset`;
      remove the flush call in `psx_exe_load`. Verify: no references remain
      (`rg 'write_queue|flush_queue|enqueue_write'`), the build succeeds, and
      PeterLemon and `psx2_test_cpu` pass.
- [x] 3.3 Delete `read_memory`, `load_width`, and `store_width` now that the
      tables and typed load/store replace them, and remove the runtime `width`
      switch from the memory path. Verify: the build has no unused-function
      warnings and PeterLemon passes.

## 4. Integration verification

- [x] 4.1 Run `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure`
      and confirm every test passes.
- [x] 4.2 Run `psx2_test_peterlemon --manifest roms/tests/peterlemon_cpu_tests.txt`
      and `psx2_test_cpu`, and confirm both match the pre-change results.
- [x] 4.3 Confirm the `emulator/bus` scenarios that remain in force: read/write
      through each alias sees the same storage, the default RAM mirror works,
      the BIOS mirror works when enabled, an unmapped access still reports a bus
      error, and a BIOS write leaves the BIOS unchanged.

## Workflow follow-up

- Archive the change with `/opsx-archive` after the tasks above are complete.
- Confirm the archived `emulator/bus` spec no longer carries the write-queue
  requirement and does carry "Stores commit immediately".
