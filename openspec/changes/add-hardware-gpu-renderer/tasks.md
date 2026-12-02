# Tasks

Prerequisite: the `optimize-gpu-host-path` change is implemented and its nearest
baseline is recorded.

## 1. Core renderer contract

- [ ] 1.1 Add the `GpuRenderer` contract and `GpuRenderState`/`GpuRenderPrim` data to `gpu.h`, route draw, line, transfer, fill, copy, and readback calls through it, and add a software adapter that calls the existing `raster.cpp` functions; verify `psx_test_gpu` is unchanged and `psx_core` still links without SDL.
- [ ] 1.2 Add renderer selection and per-backend counters to `Gpu`; verify `psx_bench` builds, the counters are zero on the software path, and `psx_cli` needs no GPU device.

## 2. Build and shader toolchain

- [ ] 2.1 Add the `PSX_BUILD_GPU` CMake option, fetch glslang and SDL_shadercross through CPM with DXC off, and add the `psx_gpu` target linked only by `psx` and optionally `psx_test_gpu`; verify configure/build succeeds both with `PSX_BUILD_GPU=ON` and with SDL disabled.
- [ ] 2.2 Add the GLSL-to-SPIR-V build step and embed the shader bytecode; verify every shader stage compiles and the build fails with a useful message on a GLSL error.
- [ ] 2.3 Add SDL_shadercross reflection and runtime shader creation; verify the renderer creates its pipelines on the reference machine and reports a clear fallback reason when reflection or shader creation fails.

## 3. Offscreen GPU vertical slice

- [ ] 3.1 Create the offscreen device, the RGBA8 colour target, the raw `R16_UINT` VRAM texture, and the pack compute pass; verify a clear/upload/download round-trip reproduces the uploaded halfwords.
- [ ] 3.2 Implement the flat and Gouraud untextured triangle and rectangle pipeline with drawing offset, scissor, and DFE/interlace row rules; verify the untextured PeterLemon polygon and rectangle references in GPU mode.
- [ ] 3.3 Implement bulk upload, fill, copy, and readback plumbing into both representations; verify the transfer-only references are exact in GPU mode.
- [ ] 3.4 Add `--renderer gpu` to the GPU harness scratch path and compare against the software images; verify the untextured suite passes and `psx_bench --path game --renderer gpu` exercises the backend.

## 4. Textured primitives and PS1 pixel rules

- [ ] 4.1 Implement 4bpp, 8bpp, and 15bpp sampling with CLUT, texture window, per-axis wrap, and transparent-texel discard; verify the textured polygon and rectangle coverage references.
- [ ] 4.2 Add modulation, dithering, raw-texture handling, and rectangle flips; verify the texture-window and dither references.
- [ ] 4.3 Add the four semi-transparency blend states, the textured semi split, and the stencil/alpha mask paths; verify the transparency and mask-bit references.
- [ ] 4.4 Implement the phase manager and dirty-tile texture feedback; verify a render-to-texture scene against the software backend, or record the external game used for the check.
- [ ] 4.5 Implement line and polyline rendering with the drawing offset, clip, Gouraud colour, and semi mode; verify the line references.
- [ ] 4.6 Implement GPU fill, copy, and readback with the documented size masking and per-axis wrap, including overlapping copies; verify the JaCzekanski copy/readback references or the existing transfer tests.

## 5. GPU presentation

- [ ] 5.1 Implement the 15/24bpp scanout shader with interlace doubling and per-axis wrap; verify its readback matches `gpu_display_row` for 15bpp, 24bpp, and 480i display modes.
- [ ] 5.2 Move the windowed frontend to an SDL_GPU swapchain with a 2-3 texture publish ring and one fence per frame; verify the window presents, pauses, resumes, and returns to the launcher without validation errors.
- [ ] 5.3 Switch the shell to `imgui_impl_sdlgpu3`; verify menus, file dialogs, drag-and-drop, and the stats title still work.
- [ ] 5.4 Reproduce the 4:3 base image, integer scaling, letterboxing, and no-resize-on-mode-change rules in the GPU presentation pass; verify the `platform/display` scenarios.
- [ ] 5.5 Add nearest, bilinear, and bicubic output scalers; verify each changes only the presented picture and a VRAM readback is unchanged.
- [ ] 5.6 Add xBR 2x and 4x; verify factor switching, the integer intermediate, and the frame cost on the reference GPU.

## 6. MSAA

- [ ] 6.1 Add 2x, 4x, and 8x sample counts to the colour/depth-stencil targets and the resolve/pack path; verify AA off is the default and golden output is unchanged.
- [ ] 6.2 Implement live AA level changes by draining the field and recreating targets and pipelines; verify switching levels while a game runs does not crash or leak.

## 7. Settings, fallback, debug, and harness

- [ ] 7.1 Add `[video] renderer`, `scale_filter`, `xbr_scale`, and `antialias` load/save/CLI/UI support; verify persistence, invalid-value warnings, and live application of filter/AA.
- [ ] 7.2 Implement `auto` selection and the fallback path for device, pipeline, and shader failures; verify a forced failure logs the reason and continues on software.
- [ ] 7.3 Materialize `gpu.vram` for debug state, the debug server, tag dumps, screenshots, and tests, and force software for GPU command tracing; verify `vram hash`, `vram rect`, and `vram dump` match the software backend for the same run.
- [ ] 7.4 Add the GPU renderer mode to `psx_test_gpu`, including offscreen execution, VRAM readback, and the explicit no-device failure; verify software and GPU modes both run the manifest.
- [ ] 7.5 Add GPU renderer counters for draws, phases, resolves, packs, and readback stalls; verify `psx_bench` reports them and the numbers are plausible on a real scene.

## 8. Integration and documentation

- [ ] 8.1 Build `psx_cli`, `psx`, `psx_test`, `psx_test_cpu`, `psx_test_peterlemon`, `psx_test_gpu`, and `psx_bench` with the GPU option on; verify the build succeeds.
- [ ] 8.2 Run `ctest --test-dir out/build/x64-windows -R psx --output-on-failure`, the PeterLemon CPU manifest, and the GPU manifest in both software and GPU modes; verify all configured suites pass.
- [ ] 8.3 Smoke-test the windowed app: launcher, a disc or PS-EXE boot, fullscreen, resize, settings persistence, AA, and each output filter; verify no window or backend failure.
- [ ] 8.4 Document the GPU build options, shader toolchain, renderer settings, known visual differences, and the software fallback; verify the documented commands run as written.
- [ ] 8.5 Run `openspec validate add-hardware-gpu-renderer --strict` and fix any spec-format findings.

## Workflow follow-up

- Archive the change after review and after the GPU harness and a real-game smoke test are recorded.
- Confirm the archived `platform/gpu-renderer` purpose and requirements match the shipped behavior.
