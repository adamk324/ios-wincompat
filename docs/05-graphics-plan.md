# Graphics Plan: Direct3D and Vulkan to Metal

## 1. Principles

- One translation per API:
  - Direct3D 10/11 -> DXMT -> Metal
  - Vulkan -> MoltenVK -> Metal
- Do not route Direct3D through Vulkan.
- On unified-memory iOS, prefer shared Metal storage and avoid staging copies.
- Do not claim a Direct3D version until it is implemented and exercised.

## 2. Direct3D 10/11: DXMT

### 2.1 Upstream shape

DXMT consists of:

- PE-side DLLs: `d3d10.dll`, `d3d11.dll`, `dxgi.dll`, plus supporting modules.
- A native unix-side `winemetal` library that talks to Metal.
- `airconv`, the DXBC-to-MSL/Metal-IR shader compiler.
- A shader/pipeline cache.

The PE side runs as guest x86-64 code under FEX. The unix side runs as native
ARM64 and is the only part touching Metal. This is the correct split: no Metal
call is ever translated.

### 2.2 Required iOS port work

| Area | Problem | Plan |
| --- | --- | --- |
| Presentation | `CreateMetalViewFromHWND` uses Wine's macOS view | Implement `winios.drv` with a `UIView` backed by `CAMetalLayer`; expose the same winemetal entry points. |
| Storage modes | `MTLResourceStorageModeManaged` is macOS-only | Convert to `Shared` on unified memory (CPU-visible) or `Private` with explicit blits; revalidate all CPU/GPU synchronization. |
| Shader compilation | Embedded metallib is built for macOS | Compile with `xcrun -sdk iphoneos metal`; verify MSL version supported by the iOS deployment target. |
| GPU family checks | Code branches on `MTLGPUFamilyMac2` | Use Apple-family feature checks; Mac-only branches are unreachable on iOS. |
| Residency | Residency sets are optional and OS-version dependent | Start without them; measure. Enable only when supported and beneficial. |
| Window size/mode | Win32 monitor/window queries | Back them with UIKit screen/window metrics. |
| Display link | macOS CVDisplayLink path | Use `CADisplayLink` on iOS. |
| Compiler/toolchain | MinGW PE + macOS native | Keep PE x86-64 cross-build; build native side with iOS clang. |

### 2.3 Storage strategy on iOS

iOS GPUs share memory with the CPU. That changes the optimal choices:

- CPU-written, GPU-read resources: `Shared` (no staging copy).
- GPU-only render targets/textures: `Private` to allow compression and avoid CPU
  mapping overhead.
- Readback: explicit blit to a `Shared` buffer; never map a `Private` resource.
- Ring buffers: `Shared` with manual hazard tracking; avoid per-frame
  allocation.

All choices are measured before becoming defaults.

### 2.4 Validation sequence

1. DXMT unit tests on macOS (existing upstream tests).
2. Headless D3D11 triangle rendering to an offscreen Metal texture on iOS
   simulator.
3. On-device triangle with `CAMetalLayer` presentation.
4. A real D3D11 application with frame capture in Xcode.
5. Only then evaluate D3D12 separately.

## 3. Vulkan: MoltenVK

### 3.1 Why MoltenVK

MoltenVK is the only mature Vulkan-on-Metal implementation that explicitly
supports iOS. It is the upstream-supported choice, not a workaround.

### 3.2 Integration

```
Vulkan guest app
  -> vulkan-1.dll (Wine winevulkan PE)
  -> winevulkan unixlib
  -> MoltenVK (ARM64 dylib)
  -> Metal
```

- Surface creation uses `VK_EXT_metal_surface` with a `CAMetalLayer` from
  `winios.drv`.
- The loader is Wine's, not the LunarG loader, to avoid a second dispatch layer.
- Enable `VK_KHR_portability_enumeration` where required.
- Respect `VK_KHR_portability_subset`.

### 3.3 Optimization

- Use `MVK_CONFIG_...` options deliberately (prefill, fast math, pipeline cache).
- Persist the MoltenVK pipeline cache in the app container, bounded.
- On unified memory, MoltenVK's shared-storage path avoids staging.
- Avoid IOSurface unless a cross-process surface is required; in single-process
  MVP it is not.
- Instrument descriptor-set updates, pipeline creation, and command-buffer
  submission.

## 4. Win32 presentation driver (`winios.drv`)

Minimal responsibilities:

- `UIWindow`/`UIView` creation for Win32 windows.
- `CAMetalLayer` creation and resizing.
- Touch-to-mouse translation; keyboard via hardware/software keyboard.
- Display link and frame pacing.
- Screen scale and orientation.
- App lifecycle notifications (background, memory warning).
- Clipboard and basic text input.

It is a display driver, not a full iOS UI toolkit. Win32 window semantics are
emulated by Wine's `win32u`.

## 5. Shader and pipeline caches

- DXMT: persist compiled Metal libraries and pipeline states, keyed by shader
  hash + Metal device + OS version.
- MoltenVK: persist the pipeline cache blob.
- Both caches are bounded, purgeable, excluded from backups, and cleared on
  incompatible runtime/driver versions.
- Metrics: hits, misses, bytes, compile time, evictions.

## 6. Synchronization and resource reuse

- One `MTLCommandQueue` per D3D/Vulkan device unless measurements show a need
  for more.
- Reuse drawables through `CAMetalLayer.nextDrawable`; never hold more than the
  layer's maximum.
- Track resource hazards explicitly in DXMT; do not rely on Metal's implicit
  tracking for untracked resources.
- Use shared events or fences for cross-queue work; avoid CPU waits.
- Frame pacing: present on the display link, not immediately after submission.

## 7. What is not claimed

- No Direct3D 12 support in the MVP.
- No Direct3D 9 or OpenGL support on iOS.
- No anti-cheat compatibility.
- No performance numbers until measured on device.
