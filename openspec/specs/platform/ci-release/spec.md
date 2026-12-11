# platform/ci-release Specification

## Purpose

Defines how slopstation turns a version tag into published release artifacts on GitHub
Actions: the runner matrix, the build and test gate, dependency caching, and
what a published release contains.

## Requirements

### Requirement: A version tag produces a published release

Pushing a tag matching `v*` SHALL build the release archives for every
supported platform, attach them to a GitHub Release for that tag, and generate
the release notes from the repository history.

#### Scenario: Tag push publishes both archives

- **WHEN** a tag `v0.1.0` is pushed
- **THEN** a GitHub Release `v0.1.0` exists with the Windows and Linux archives attached

#### Scenario: A draft is not left behind on success

- **WHEN** every pipeline job succeeds
- **THEN** the release is published rather than left as a draft

### Requirement: The pipeline can be run without publishing

A manual workflow dispatch SHALL build and test the same artifacts and expose
them as workflow artifacts, without creating or modifying a GitHub Release.

#### Scenario: Manual run does not publish

- **WHEN** the release workflow is started by hand for a branch
- **THEN** the archives are downloadable from the workflow run and no release is created

### Requirement: The pipeline builds the supported platform matrix

The workflow SHALL build Windows x64 on a Windows runner with the project's
Windows Release preset and Linux x64 on an Ubuntu 26.04 runner with the
project's Linux Release preset, with the windowed application enabled.

#### Scenario: Windows job uses the MSVC preset

- **WHEN** the Windows job configures the project
- **THEN** it uses the `x64-windows` configure preset and the `x64-windows-rel` build preset

#### Scenario: Linux job uses the clang preset

- **WHEN** the Linux job configures the project
- **THEN** it uses the `x64-linux` configure preset and the `x64-linux-rel` build preset on `ubuntu-26.04`

#### Scenario: Linux dependencies are installed, not assumed

- **WHEN** the Linux job prepares the image
- **THEN** it installs the SDL3 build headers the preset's dependency needs before configuring

### Requirement: The Linux archive states its distribution baseline

The Linux archive SHALL be built against the glibc of Ubuntu 26.04, and the
release notes SHALL state that the Linux archive requires Ubuntu 26.04 or a
distribution with an equal or newer glibc.

#### Scenario: Baseline is documented

- **WHEN** the Linux release is published
- **THEN** its release notes name the minimum glibc it was built against

### Requirement: Publishing is gated on the emulator test suite

The workflow SHALL build the test targets and run the project's `slopstation` test
suite on both platforms before any archive is published, and a failing test
SHALL fail the run and leave no new release.

#### Scenario: A failing test blocks the release

- **WHEN** a test in the `ctest -R slopstation` suite fails
- **THEN** the workflow fails and no archive is published for that tag

#### Scenario: BIOS-dependent tests skip cleanly

- **WHEN** the workflow runs without a BIOS image
- **THEN** the suite passes with the BIOS-dependent tests skipped rather than failing

### Requirement: Fetched dependencies survive between runs

The workflow SHALL cache the package manager's source cache and restore it on
later runs, so a repeat build reuses the fetched third-party sources instead of
cloning them again.

#### Scenario: Second run restores the cache

- **WHEN** the workflow runs a second time for the same dependency revisions
- **THEN** the dependency checkout step reports a cache hit and does not clone the packages again

### Requirement: A release ships checksums

Each release SHALL attach a checksum file covering every archive it publishes,
and the release notes SHALL name the checksum file.

#### Scenario: Checksums match the archives

- **WHEN** the release assets are downloaded
- **THEN** the checksum file lists each archive and its SHA-256 digest matches the downloaded file
