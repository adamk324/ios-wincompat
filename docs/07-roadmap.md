# Phased Implementation Roadmap

Each phase has an exit criterion that can be checked in CI or on a device.
Phases are sequential, but independent research tasks may run in parallel.

## Phase 1 - Technical feasibility (complete for desktop research)

Deliverables: feasibility report, architecture, dependency matrix, FEX-Darwin
integration plan, graphics plan, performance plan, this roadmap, upstream audit.

Exit criteria:

- [x] Upstream revisions audited and pinned.
- [x] Platform dependencies documented with file-level evidence.
- [x] FEX embedding path assessed.
- [x] Hard blockers identified and honestly stated.
- [ ] Confirmed on a physical iPhone (moved to Phase 3/6).

## Phase 2 - Build infrastructure

Deliverables:

- GitHub repository with CI.
- Host-services library (`core/`) with unit tests.
- Minimal iOS host app (`app/ios/`) compiled unsigned for arm64.
- Dependency manifest with pinned commits and licenses.
- Build scripts for FEX, Wine, DXMT, MoltenVK targeted at iOS.

Exit criteria:

- CI builds and tests host services on macOS and Windows.
- CI cross-compiles the iOS app for arm64 device.
- Unsigned `.app` artifact is downloadable from a successful run.
- Every third-party version is pinned by commit hash.

## Phase 3 - CPU runtime

Progress:

- [x] FEXCore builds as a static library for macOS x86_64 and iOS arm64
  (CI run `50550300333`, verified with `lipo`).
- [x] FEX ARM64 emitter smoke test passes on Darwin (CI run `50557465222`,
  6/6 encoding checks).
- [x] Translated guest x86-64 code executes under the VIXL ARM64 simulator on
  Darwin (CI run `50565133569`: `RAX = 42`, `RBX = 6`). Device execution is
  still pending.
- [x] FEXCore linked into the iOS host app with an on-device guest test
  (CI run `50566529062`; unsigned IPA artifact produced).
- [ ] Darwin allocator/JIT write scope integrated into FEXCore.
- [ ] Darwin signal delegator.
- [ ] Minimal x86-64 execution harness (VIXL simulator on Intel CI).
- [ ] Benchmarks: instructions/second, JIT compile time, code cache size, RSS.

Deliverables:

- FEXCore built for Darwin/iOS as a library.
- Darwin allocator/JIT write scope.
- Darwin signal delegator.
- Minimal x86-64 execution harness.
- Benchmarks: instructions/second, JIT compile time, code cache size, RSS.

Exit criteria:

- A hand-written x86-64 test block executes correctly on macOS arm64.
- The same test passes in the iOS simulator.
- The same test passes on a physical iPhone with JIT entitlement.
- Memory and compile-time numbers are recorded.

## Phase 4 - Windows compatibility

Deliverables:

- Wine built for iOS with the in-process server.
- `winios.drv` minimal windowing.
- FEX `SyscallHandler` -> Wine wow64 bridge.
- A trivial x86-64 Windows PE runs and exits with the expected code.

Exit criteria:

- `hello.exe` (console) runs on device.
- `NtAllocateVirtualMemory`, file I/O, and thread creation work through the
  bridge.
- Child process creation fails with a documented status, not a crash.
- No `fork`/`exec` in the runtime path (verified by source audit in CI).

## Phase 5 - Graphics

Deliverables:

- DXMT ported to iOS (storage modes, presentation, shader target).
- MoltenVK integrated through winevulkan.
- Headless and on-screen triangle tests for both APIs.
- Frame-capture traces.

Exit criteria:

- D3D11 triangle presents on device.
- Vulkan triangle presents on device.
- Pipeline caches persist across launches.
- Resource allocation counters match Metal's reported usage within tolerance.

## Phase 6 - Optimization and validation

Deliverables:

- Profile reports for at least one real D3D11 application and one Vulkan
  application.
- Before/after measurements for each optimization.
- Stable memory behavior over a long run.
- Compatibility database (app, status, notes).

Exit criteria:

- No unbounded memory growth over 30 minutes.
- Frame pacing within the target budget for the chosen workload.
- Every claimed improvement has a reproducible benchmark.

## Completed milestones

**M1: host services + iOS app shell + CI.**

**M2: FEXCore Darwin build.** FEXCore is fetched at a pinned revision, patched
for Darwin, and compiled as `libFEXCore.a` for macOS x86_64 and iOS arm64 in CI
(run `50550300333`). Execution of translated code is the next step.

## M1 details

Implemented in this repository:

- `core/`: virtual memory arena with JIT capability probing and write scopes,
  futex-like wait/wake, process memory/CPU statistics, metrics and scoped timers.
- `tests/`: host unit tests, including real ARM64/x86-64 code emission and
  execution when JIT is available.
- `app/ios/`: minimal UIKit host that displays runtime capability diagnostics.
- `.github/workflows/ci.yml`: macOS host tests, Windows host tests, unsigned iOS
  device build, artifact upload.

Not implemented yet: FEX, Wine, DXMT, MoltenVK integration. This is intentional:
the first milestone establishes the Darwin/iOS host foundation those components
will share.
