# Performance and Memory Strategy

## 1. Rules

- Correctness first. A faster wrong emulator is worthless.
- No performance claim without a measured baseline and a reproducible method.
- Every optimization has a counter, a bottleneck hypothesis, and a before/after
  measurement.
- Memory is a first-class budget on iOS because jetsam kills processes.

## 2. Metric definitions

| Metric | Definition | Source |
| --- | --- | --- |
| RSS | Resident physical memory of the process | Mach `task_info`, Win32 `GetProcessMemoryInfo`, Linux `/proc/self/statm` |
| Peak RSS | Maximum resident memory | `resident_size_max`, `PeakWorkingSetSize`, `/proc/self/status` |
| CPU time | User + system CPU time | `getrusage`, `GetProcessTimes`, `clock_gettime` |
| JIT compile time | Time spent in FEX block compilation | FEX profiler / scoped timer |
| JIT bytes | Bytes emitted into the code cache | FEX code cache counters |
| Code cache hit rate | Block lookups served from cache / total | FEX lookup counters |
| Disk cache hit rate | Blocks loaded from disk / lookups | FEX disk cache counters |
| Shader compile time | Time in DXMT/airconv or MoltenVK pipeline creation | Graphics hooks |
| Graphics allocations | Count and bytes of Metal buffers/textures | DXMT/MoltenVK counters |
| Frame time | Present-to-present and GPU completion | Metal command buffer timestamps / display link |
| Cache utilization | Entries, bytes, hits, evictions | Bounded cache counters |

## 3. Instrumentation architecture

```
core/metrics (this repo)
  - atomic counters
  - scoped timers
  - process memory and CPU snapshots
  - JSON snapshot for CI and in-app diagnostics
        ^                    ^
        |                    |
   FEX hooks           DXMT / MoltenVK hooks
   (compile, cache)    (shader, resources, frames)
```

The MVP core library implements the counters, timers, memory/CPU queries, and a
self-test. FEX and graphics hooks are added when those components are
integrated. No mock counters are used: every metric is either measured by the
platform or incremented by real code.

## 4. Measurement methodology

1. Fix the device, iOS version, thermal state, and build configuration.
2. Warm up the workload (shader caches may be cold on first run).
3. Run at least three trials; report median and spread, not a single run.
4. Report both wall time and CPU time, plus peak RSS.
5. Keep the exact workload, guest binary hash, and commit hash with the numbers.
6. Distinguish simulator from device results. Simulator results are never used
   for performance claims.

## 5. Memory strategy

### 5.1 Reduce duplication

- One guest copy of PE images; no second translated copy beyond the code cache.
- Unified-memory Metal buffers use `Shared` where the CPU writes and GPU reads.
- Avoid staging buffers when a shared resource is legal.
- No IOSurface in the single-process MVP.

### 5.2 Lazy loading

- Wine builtin DLLs load on demand.
- Graphics unix libraries initialize on first D3D/Vulkan use.
- FEX disk cache is mapped read-only and paged in on demand.

### 5.3 Bounded caches

Every cache has a hard byte limit and an eviction policy:

| Cache | Default bound | Configurable |
| --- | --- | --- |
| FEX in-memory code cache | 256 MiB | Yes |
| FEX disk cache | 512 MiB | Yes |
| DXMT shader/pipeline cache | 256 MiB | Yes |
| MoltenVK pipeline cache | 64 MiB | Yes |

Defaults are starting points, not measured optima. They will be tuned on device.

### 5.4 Reclaim under pressure

- Respond to `didReceiveMemoryWarning`.
- `madvise(MADV_FREE)` / decommit unused code-cache regions.
- Drop caches before the OS jetsams the process; report what was dropped.

## 6. CPU strategy

- Native ARM64 Wine; translate only guest code.
- JIT block linking to avoid dispatcher round-trips.
- Persistent disk cache to avoid recompiling across launches.
- Bounded inline caches and block lookup tables.
- Minimize syscall bridge crossings; batch where Windows semantics allow.
- Avoid unnecessary thread creation; reuse Wine's thread pool.
- TSO emulation is expected to be a major cost: measure atomic-heavy workloads
  with FEX TSO on/off where correctness permits.

## 7. Graphics strategy

- Direct D3D->Metal and Vulkan->Metal; no intermediate API.
- Shared storage on unified memory; private storage for GPU-only resources.
- Render pipeline state caching; never recompile a pipeline per draw.
- Reuse descriptor sets and argument buffers.
- Triple-buffer dynamic data; no per-frame allocations.
- Present on the display link; avoid blocking on drawable acquisition.

## 8. Baseline and comparison plan

| Comparison | Purpose |
| --- | --- |
| Same guest app under FEX on macOS/ARM64 vs native ARM64 Windows (if available) | CPU translation overhead |
| DXMT on macOS vs DXMT on iOS device | Graphics port overhead |
| MoltenVK on macOS vs MoltenVK on iOS device | Vulkan path overhead |
| TSO emulation on vs off (correctness-permitting) | Memory-model cost |
| Cache enabled vs disabled | JIT amortization benefit |

No numbers are filled in yet. Any number that appears in a future report must
come with the raw capture and the commit hash.

## 9. Profiling tools

- Xcode Instruments: Time Profiler, Metal System Trace, Allocations, Leaks, VM
  Tracker.
- `os_signpost` intervals emitted by the runtime.
- FEX's built-in profiler (gpuvis/Tracy backends upstream).
- The JSON snapshot from `wincompat_host` for CI-visible regressions.

## 10. Acceptance thresholds for the MVP

These are gates, not claims:

- The runtime starts and runs a trivial x86-64 PE on device without crash.
- A D3D11 triangle presents at least 30 frames continuously on the target device.
- Peak RSS for the triangle workload is under 1 GiB.
- No unbounded cache growth across a 10-minute run.
- Every reported frame has a corresponding GPU completion timestamp.
