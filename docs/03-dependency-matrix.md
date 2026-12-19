# Dependency and Compatibility Matrix

Pinned upstream revisions are the HEAD of each project's default branch at audit
time (2026-12-19). They will be re-pinned in a dependency manifest before any
component is vendored or built in CI.

## 1. Core upstream components

| Component | Repository | Pinned commit | License | Upstream platforms | iOS status | Port work | Risk |
| --- | --- | --- | --- | --- | --- | --- | --- |
| FEX-Emu | FEX-Emu/FEX | `9e48af430ede0a47ed31fad0d76e1aebe8e1549e` | MIT | Linux, Windows ARM64 | Not supported | Darwin host allocator/JIT memory, signals, TLS/CPU index, disk cache, CMake platform gate | Medium |
| Wine | wine-mirror/wine | `c8cb72863a2413b76c292ed9f2bd79cfcd1ecb32` | LGPL-2.1+ | Linux, macOS, Windows, BSDs | Not supported | Single-process server, no fork/exec, UIKit driver, JIT memory, sandbox paths | High |
| DXMT | 3Shain/dxmt | `f9bff574266e135291e00099de2268738b1f72ce` | LGPL-2.1+ | macOS (Wine) | Not supported | Metal storage modes, UIKit Metal view, iOS metallib, feature-family review | Medium |
| MoltenVK | KhronosGroup/MoltenVK | `5189f8de86ec365860f63bf1da736815cfaea5cd` | Apache-2.0 | macOS, iOS, tvOS, visionOS | Supported upstream | Wine surface plumbing, cache sizing, portability subset configuration | Low |

## 2. Build and toolchain dependencies

| Dependency | Used by | CI source | Notes |
| --- | --- | --- | --- |
| CMake >= 3.24 | this repo, FEX, MoltenVK | GitHub runner | iOS builds use the Xcode generator. |
| Xcode + iPhoneOS SDK | this repo, FEX, DXMT, MoltenVK | `macos-14` runner | Deployment target 17.0 in the MVP. |
| Clang/LLVM | FEX, DXMT, MoltenVK | Xcode | FEX rejects GCC and MSVC. |
| Python 3.9+ | FEX build | runner | FEX build scripts. |
| Meson + Ninja | DXMT | runner (`brew` if absent) | DXMT uses Meson. |
| MinGW-w64 (LLVM) | Wine PE side, DXMT PE side | runner / pinned toolchain | Windows PE DLLs must be cross-compiled for x86-64 and ARM64. |
| Vulkan-Headers | MoltenVK, Wine | pinned submodule | Must match MoltenVK's expected header version. |
| Metal shader compiler | DXMT | Xcode | Target `-sdk iphoneos` for device builds. |

## 3. Darwin / iOS platform API matrix

| API / facility | macOS | iOS | Used by | Port implication |
| --- | --- | --- | --- | --- |
| `mmap` / `mprotect` | Yes | Yes | FEX, Wine | Works, but executable mappings need JIT authorization. |
| `MAP_JIT` | Yes | Entitlement-gated | FEX code cache, Wine PE mapping | Must be probed at startup; no silent fallback. |
| `pthread_jit_write_protect_np` | Yes (Apple Silicon) | **Unavailable in the iOS SDK** (macOS-only; the `..._supported_np` probe requires iOS 17.4+) | FEX JIT writes | On iOS, write directly to the entitled `MAP_JIT` mapping; invalidate icache after writes; validate on device. |
| `mach_vm_map` / `mach_vm_region` | Yes | Yes | Wine virtual memory | Keep; no change expected. |
| `fork` / `execve` / `posix_spawn` | Yes | Not allowed for app binaries | Wine process creation, wineserver | Must be removed from runtime path. |
| `dlopen` of bundled dylibs | Yes | Yes, if signed with app | Wine unixlibs, MoltenVK | All dylibs must be embedded and signed. |
| `posix_shm` / file-backed shared memory | Yes | App-container only | Wine server, caches | In-process server reduces need; keep files in container. |
| `pthread` | Yes | Yes | FEX, Wine | Direct. |
| Darwin signals / `ucontext_t` | Yes | Yes | FEX fault handling, Wine exception handling | New glue layer; chain with Wine handlers. |
| Mach exceptions | Yes | Yes | Wine debugging/exception path | Investigate integration with FEX signal handling. |
| `TPIDRRO_EL0` CPU index | Not as Linux | Not available | FEX host features | Disable; use TLS fallback. |
| Hardware x86-TSO | Not exposed | Not exposed | FEX performance | Use FEX atomic TSO emulation; measure. |
| Hardware 16 KiB pages | Yes on Apple Silicon | Yes | FEX, Wine, graphics | Keep 4 KiB guest pages; align host mappings to 16 KiB. |
| `MTLResourceStorageModeManaged` | Yes | **No** | DXMT | Replace with Shared/Private and explicit sync. |
| `MTLResourceStorageModeShared` | Yes | Yes | DXMT, MoltenVK | Prefer on unified memory. |
| `CAMetalLayer` | Yes | Yes | Wine macdrv / winemac, DXMT, MoltenVK | Implement in `winios.drv` on a `UIView`. |
| AppKit / `NSView` | Yes | **No** | `winemac.drv` | Replace with UIKit. |
| UIKit | No | Yes | new display driver | Implement window/event/lifecycle glue. |
| IOSurface | Yes | Yes | macOS cross-process swapchain | Not needed in single-process MVP. |
| `MTLCopyAllDevices` | Yes | **No** (iOS has one device) | Wine `cocoa_display.m` | Use `MTLCreateSystemDefaultDevice`. |
| `MTLGPUFamilyMac*` | Yes | **No** | DXMT feature checks | Branch on Apple families. |
| `MTLResidencySet` | macOS 15+ | iOS 18+ (verify) | potential optimization | Optional; measure. |
| `os_signpost` | Yes | Yes | telemetry | Use for Instruments. |

## 4. Translation-path matrix

| Application API | Guest module | Bridge | Native implementation | Metal path | MVP status |
| --- | --- | --- | --- | --- | --- |
| D3D10 | `d3d10.dll` (DXMT) | winemetal | DXMT Metal backend | Direct | Planned |
| D3D11 | `d3d11.dll` (DXMT) | winemetal | DXMT Metal backend | Direct | Planned |
| DXGI | `dxgi.dll` (DXMT) | winemetal | DXMT | Direct | Planned |
| D3D12 | DXMT d3d12 (upstream WIP) | winemetal | not claimed | Direct | Out of scope |
| Vulkan | `vulkan-1.dll` (winevulkan) | winevulkan unixlib | MoltenVK | Direct | Planned |
| OpenGL | Wine's opengl32 | macOS OpenGL | iOS has no desktop OpenGL (OpenGL ES is deprecated and not a drop-in for Wine's opengl32) | - | Not supported on iOS |
| DirectDraw/D3D8/9 | Wine ddraw/d3d8/d3d9 | OpenGL | - | - | Not supported (no desktop OpenGL on iOS) |

Note: iOS has no OpenGL. Any Windows application that requires OpenGL or
Direct3D 8/9 cannot be supported by this runtime without a new Metal-based
translation layer.

## 5. Guest/runtime architecture matrix

| Host | Guest | Model | Status |
| --- | --- | --- | --- |
| ARM64 iOS | x86-64 PE | FEX JIT + Wine WoW64 | MVP target |
| ARM64 iOS | ARM64 PE | Native Wine | Future; not needed to run x86-64 apps |
| ARM64 iOS | x86 32-bit | FEX + WoW64 | Out of scope |
| ARM64 iOS | ARM64EC PE | Wine ARM64EC | Investigate later |

## 6. CI capability matrix

| Check | Where | What it proves | What it does not prove |
| --- | --- | --- | --- |
| Host unit tests | macOS/Windows/Linux runner | Host services compile and behave | iOS runtime behavior |
| iOS device build | macOS runner + Xcode | Code compiles and links for arm64 iOS | It runs or renders |
| iOS simulator run | macOS runner (if added) | Basic launch logic in simulator | JIT entitlement, Metal parity, memory limits |
| Physical device run | User's iPhone | JIT, Metal, memory, lifecycle, performance | - |

## 7. Development JIT tooling (not runtime dependencies)

| Tool | Repository / commit | License | Role | Notes |
| --- | --- | --- | --- | --- |
| StikDebug | `StikDebug/StikDebug` @ `a70698fb4d720c8dfcbe98b444e28ebfb8fe2b36` | AGPL-3.0 | On-device debugger/JIT enabler | iOS 17.4+; target app must have `get-task-allow`; pairing file and loopback VPN required. |
| LiveContainer | `LiveContainer/LiveContainer` @ `8db91242de6e8aba139bbb97dcd897dc7ea6294b` | AGPL-3.0 | Hosts apps without installing them | Used as a separate development host, not linked into the runtime. |

Owner-reported: StikDebug + LiveContainer enables JIT on iOS 27.2.1. Not
independently validated by this project. See
[10-jit-provisioning.md](10-jit-provisioning.md).
