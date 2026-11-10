# Tasks

## 1. Verify foundation behavior

- [x] 1.1 Build `psx2` and `psx2_test`, then run `ctest --test-dir out/build/x64-windows -R psx2 --output-on-failure` and confirm the suite passes
- [x] 1.2 Verify arena behavior against `specs/core/arena/spec.md`: alignment, zeroing, growth beyond the initial commit, non-power-of-two commit grains, scratch restore, clear, and teardown
- [x] 1.3 Verify string behavior against `specs/core/strings/spec.md`: literal lengths, default views, equality and ordering, case folding, find/cut/trim, clone/concat/join, C-string conversion, and hashing
- [x] 1.4 Verify diagnostics against `specs/core/diagnostics/spec.md` in both debug and release builds, including failure output and termination
- [x] 1.5 Verify `specs/platform/memory/spec.md`: exactly one platform source is compiled, generic code has no platform headers or `#ifdef` branches, and the Win32 build links successfully

## 2. Align documentation

- [x] 2.1 Review `AGENTS.md` and `openspec/config.yaml` against the four new specs and update stale statements; verify every referenced path exists
- [x] 2.2 Review `AGENTS.md` and confirm the spec workflow, capability names, and foundation rules match `openspec/config.yaml` and the specs

## 3. Final verification

- [x] 3.1 Run `cmake --build --preset x64-windows-rel --target psx2 psx2_test`, run the `psx2` CTest, and confirm the existing `psx` target still builds
- [x] 3.2 Run `openspec validate --all` and confirm this change and all new specs pass

## Workflow follow-up

- Archive this change after review so the four capability specs become main specs.
- Confirm `openspec/specs/core/arena`, `core/strings`, `core/diagnostics`, and `platform/memory` exist after archive.
- Confirm `openspec view` lists the four new specs and no active changes after archive.
