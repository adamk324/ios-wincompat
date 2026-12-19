# Phase 1 - Technical Feasibility Report

- Date: 2026-12-19
- Scope: independent Windows compatibility runtime for iOS on Apple Silicon
- Method: direct inspection of shallow upstream clones (FEX-Emu/FEX, 3Shain/dxmt,
  KhronosGroup/MoltenVK, wine-mirror/wine) plus platform-documentation review.
  No existing iOS compatibility project was used as a source or reference.
- Evidence: exact revisions and file-level findings are in
  [08-upstream-audit.md](08-upstream-audit.md).

## 1. Executive verdict

**The project is technically feasible as an experimental, sideloaded,
JIT-entitled iOS runtime. It is not feasible today as an App Store
application, and multi-process Windows applications are not feasible in the
first implementation.**

| Subsystem | Verdict | Confidence | Reason |
| --- | --- | --- | --- |
| FEXCore as an embedded ARM64 JIT | Feasible | High | FEXCore is already host-abstracted and FEX ships a Wine/WoW64 embedding for Windows ARM64. |
| FEX host integration on Darwin/iOS | Feasible with real port work | Medium | Missing pieces are JIT-capable memory, signal/ucontext glue, TLS/CPU-index, disk cache. |
| Wine on Darwin | Upstream works on macOS | High | Wine has a mature macOS ARM64 unix layer. |
| Wine on iOS | Hard, bounded for single-process | Low-Medium | Wine's process model is built on `fork`/`exec`; iOS forbids it. An in-process server and single-process model are required. |
| DXMT on iOS | Feasible with porting | Medium | D3D core is portable Metal C++; macOS-only storage modes and Cocoa presentation must be replaced. |
| MoltenVK on iOS | Feasible | High | MoltenVK explicitly supports iOS and Apple Silicon. |
| Physical-device validation | Not done | - | No iPhone was available. CI only compiles and can run simulator tests. |

The recommended MVP is deliberately narrow: **one iOS process, one Windows
process, x86-64 guest applications, D3D10/11 and Vulkan titles, JIT via a
development signing entitlement, and no claims of App Store distribution.**

## 2. Why this architecture is different from a Linux-in-a-VM design

The runtime does not boot Linux, does not run a Linux root filesystem, and does
not translate Wine itself.

- Wine's ARM64 code runs natively on the iPhone CPU.
- FEX translates only guest x86/x86-64 application and PE code.
- Guest Windows system calls are forwarded through Wine's WoW64 interface to the
  native ARM64 Wine `ntdll`, then to Darwin.
- Direct3D 10/11 goes directly to DXMT, then Metal. Vulkan goes directly to
  MoltenVK, then Metal. No Vulkan hop is introduced for Direct3D.

This keeps the translation boundary around the guest application, not around the
entire Windows environment.

## 3. What the upstream audit proved

### 3.1 FEX

1. FEX's top-level build accepts only Linux and Windows hosts today:
   `CMakeLists.txt` rejects any other `CMAKE_SYSTEM_NAME`.
2. FEXCore is separated from the Linux userspace environment. The Linux
   emulation layer, rootfs handling, `FEXServer`, and binfmt logic live under
   `Source/Tools/LinuxEmulation` and related tools, not in the JIT core.
3. FEXCore has an explicit host allocation seam
   (`FEXCore::Allocator::VirtualAlloc`, `VirtualProtect`, `mmap` hooks). On
   Windows it uses `VirtualAlloc`; on POSIX it uses `mmap`/`mprotect`.
4. FEX already embeds into Wine on Windows ARM64. `Source/Windows/WOW64/Module.cpp`
   implements a `SyscallHandler` that forwards guest system calls to
   `Wow64SystemServiceEx` and `__wine_unix_call_dispatcher`. The ARM64EC module
   does the same for ARM64EC.
5. FEX has a persistent disk cache with a pluggable file mapper
   (`FEXCore/Source/Interface/Core/DiskCache.cpp`).
6. FEX has **no interpreter CPU backend**. The `Interpreter` directory contains
   fallbacks only. JIT is therefore mandatory.
7. FEX's internal guest page size is 4 KiB while the host page size is a runtime
   parameter, which matters on Apple Silicon's 16 KiB pages.

### 3.2 Wine

1. Wine already runs on macOS/ARM64 and has Mach-based virtual-memory management
   plus a Cocoa/Metal presentation path in `winemac.drv`.
2. Wine creates Windows processes with `fork()` + `exec_wineloader()`
   (`dlls/ntdll/unix/process.c`), and the loader execs `wineserver`. iOS
   applications cannot fork or exec arbitrary binaries.
3. Wine does not use `MAP_JIT` anywhere in the audited tree. On iOS, executable
   memory must be JIT-authorized.
4. Wine has WoW64 infrastructure and ARM64EC support, which is the interface FEX's
   Windows backend targets.
5. Wine has no UIKit/iOS display driver; `winemac.drv` is AppKit-based.

### 3.3 DXMT

1. DXMT is a Direct3D 10/11 (and an in-progress D3D12) implementation on Metal,
   licensed LGPL-2.1-or-later.
2. Its resource code actively requests `MTLResourceStorageModeManaged`, which
   does not exist on iOS. Unified-memory iOS needs `Shared` or `Private` storage
   plus explicit synchronization.
3. Presentation is indirect: `CreateMetalViewFromHWND` reaches Wine's macOS
   driver for a `CAMetalLayer`. An iOS driver must provide the layer from a
   `UIView`.
4. Embedded Metal shaders are compiled with `xcrun -sdk macosx metal`; an iOS
   target needs the `iphoneos` SDK.
5. GPU-family checks include Mac-family branches. iOS devices expose Apple
   families, so those paths need review rather than blind reuse.

### 3.4 MoltenVK

1. MoltenVK is an official Vulkan-on-Metal implementation for macOS, iOS, tvOS,
   and visionOS, licensed Apache-2.0.
2. It supports `VK_EXT_metal_surface`, which is the surface path Wine's
   `winevulkan` already uses on macOS.
3. Khronos has deprecated MoltenVK in favor of a macOS-focused successor, but
   MoltenVK remains the recommended option for iOS. This is a maintenance risk,
   not a feasibility blocker.

## 4. Hard constraints and blockers

| # | Constraint | Evidence | Impact | Mitigation | Residual risk |
| --- | --- | --- | --- | --- | --- |
| B1 | iOS forbids writable-executable pages without JIT authorization | Apple platform security; FEX requires JIT | Blocks all CPU emulation | Development signing with a JIT-authorized process and `MAP_JIT`. Debugger-based enablers (StikDebug, optionally with LiveContainer) provide a sideloaded development route on iOS 17.4+; the project owner reports it working on iOS 27.2.1. The iOS SDK does not expose `pthread_jit_write_protect_np` (macOS-only), so mappings are written directly. See [10-jit-provisioning.md](10-jit-provisioning.md). | High. Without JIT authorization the runtime cannot run. App Store distribution is effectively excluded. |
| B2 | iOS apps cannot `fork`/`exec` | Wine `spawn_process`, `exec_wineserver` | Blocks Wine's normal process and server model | In-process `wineserver` thread; single Windows process; fail cleanly on child-process creation | High. Some installers and launchers will not work. |
| B3 | iOS sandbox and code-signing rules | Apple platform rules | Blocks arbitrary binaries, unsigned dylibs, unrestricted filesystem | Ship all modules signed inside the app bundle; app-container drive mapping; no `Z:\` root | Medium |
| B4 | iOS memory limits and jetsam | Apple platform behavior | Large games may be killed; FEX + Wine + caches consume memory | Bounded caches, lazy loading, `MADV_FREE`/decommit, memory telemetry | Medium-High |
| B5 | Darwin host page size is 16 KiB on Apple Silicon | FEX page-size abstraction; Wine mach VM code | Alignment bugs in JIT, code cache, graphics buffers | Keep host and guest page sizes distinct; test 16 KiB assumptions in CI on macOS ARM64 | Medium |
| B6 | Hardware x86-TSO is not exposed by Darwin | FEX enables it via Linux `prctl` | FEX falls back to atomic-based TSO emulation, costing performance | Measure first; investigate whether Apple exposes a supported per-process mode | Medium |
| B7 | DXMT assumes macOS Metal features | `StorageModeManaged`, Cocoa layer, macOS metallib target | Rendering path fails or is slow on iOS | Port to shared/private storage, UIKit layer, iOS metallib; keep MoltenVK as the independent Vulkan path | Medium |
| B8 | CPU-index register `TPIDRRO_EL0` is not available as on Linux | FEX `SupportsCPUIndexInTPIDRRO` | Some RDPID/RDTSCP paths fall back | Disable the feature flag; use TLS fallback; measure | Low |
| B9 | Emission of guest code requires instruction-cache coherency handling | Apple Silicon requires cache invalidation after code writes | Subtle corruption if omitted | Always `sys_icache_invalidate` after writing JIT code, inside the JIT write scope | Medium |

## 5. Explicit non-goals for the first implementation

- Running Windows kernel drivers.
- Multi-process Windows applications, services, or installers that spawn
  helpers.
- Direct3D 12, DirectX Raytracing, or anti-cheat-protected games.
- App Store distribution.
- 32-bit x86 guests. FEX supports both, but the MVP targets x86-64 only.
- Claiming performance numbers that have not been measured on a device.

## 6. Key design decisions

1. **One address space, one iOS process.** All Windows processes in the MVP are
   represented by one process. The `wineserver` event loop becomes an embedded
   thread. Child-process requests return a documented failure instead of
   silently doing nothing.
2. **FEX is embedded as a library, not as the FEX Linux environment.** We build
   FEXCore plus the minimal common layer and provide our own Darwin host
   services and Wine syscall handler.
3. **Wine stays ARM64-native.** Only guest PE code runs under FEX. We do not
   emulate Wine's own ARM64 modules.
4. **Direct3D stays on DXMT->Metal and Vulkan stays on MoltenVK->Metal.**
   No Direct3D->Vulkan conversion.
5. **JIT is a first-class platform capability, not a hidden assumption.** The
   runtime probes `MAP_JIT` at startup and reports a clear, user-visible error if
   the entitlement is absent.
6. **Every optimization is instrumented before it is claimed.** The core
   library already exposes memory, CPU, JIT, shader, frame, allocation, and cache
   counters.

## 7. Go / no-go

**Go** for a bounded MVP:

- single-process applications,
- x86-64 guest,
- D3D10/11 and Vulkan workloads,
- development-signed build with JIT entitlement,
- validation on a physical iPhone before any performance claim.

**No-go** for:

- App Store distribution with FEX's JIT backend (would require a new interpreter
  backend, which would be dramatically slower and is not currently upstream),
- multi-process applications in the first milestone,
- any claim that macOS support implies iOS support.

## 8. Falsifiers

The plan should be revised, not defended, if:

- a JIT-capable signing path cannot be obtained for a development device;
- Wine's server cannot be embedded in-process well enough to run a single
  process;
- DXMT's managed-storage dependency is pervasive enough that the D3D path
  cannot work on iOS;
- measured FEX TSO emulation overhead makes the target workload unplayable;
- iOS jetsam limits make the Wine+FEX memory footprint unworkable even with
  bounded caches.

## 9. Next milestone

The first buildable milestone in this change is the host-services library plus a
minimal iOS host application, compiled and unit-tested by GitHub Actions. It
validates the Darwin/iOS memory, JIT write-scope, wait/wake, and telemetry
foundations that FEX and Wine will both depend on.
