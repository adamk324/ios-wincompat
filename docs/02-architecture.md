# Runtime Architecture

## 1. Goals

- Run x86-64 Windows PE applications on an ARM64 iPhone with a single iOS
  process.
- Keep Wine's own code native ARM64.
- Keep exactly one graphics translation per API: D3D -> DXMT -> Metal, Vulkan ->
  MoltenVK -> Metal.
- Make memory and CPU overhead observable at every boundary.

## 2. MVP process architecture

```
iOS application process (signed; JIT-authorized for development)
+---------------------------------------------------------------------------+
| UIKit shell (main thread)                                                 |
|   UIWindow -> UIViewController -> CAMetalLayer-backed view                 |
|   lifecycle, memory warnings, background/foreground                        |
+---------------------------------------------------------------------------+
| Wine host side (ARM64, native)                                            |
|   ntdll.so / unixlib        Mach + BSD virtual memory, signals, threads    |
|   wineserver (embedded)     event loop thread; single Windows process      |
|   win32u + winios.drv       UIKit windows, events, CAMetalLayer surfaces   |
|   winemetal / winevulkan   native Metal / MoltenVK unix libraries          |
+---------------------------------------------------------------------------+
| WoW64 boundary                                                            |
|   guest ntdll (x86-64 PE)  <->  wow64  <->  host ntdll (ARM64)             |
+---------------------------------------------------------------------------+
| FEXCore (AArch64 JIT)                                                     |
|   translates x86-64 guest code; one context, many guest threads           |
|   SyscallHandler -> Wine wow64 services -> host ntdll -> Darwin           |
|   SignalDelegator -> Darwin signal/ucontext glue <-> Wine exception path  |
+---------------------------------------------------------------------------+
| Guest x86-64 PE modules                                                   |
|   application.exe                                                         |
|   d3d11.dll / d3d10.dll / dxgi.dll (DXMT)  -> winemetal -> Metal           |
|   vulkan-1.dll (winevulkan)                -> MoltenVK  -> Metal           |
+---------------------------------------------------------------------------+
```

Everything above is in one address space and one iOS process.

## 3. Component responsibilities

### 3.1 FEXCore

- Decode x86-64, build IR, optimize, and emit AArch64.
- Manage guest thread context, code cache, and block lookup.
- Call a host-provided `SyscallHandler` for guest `syscall` instructions.
- Call a host-provided `SignalDelegator` for guest faults.
- Never manage iOS processes or files directly.

FEX's Linux environment (`FEXInterpreter`, rootfs, `FEXServer`, binfmt) is not
part of the runtime.

### 3.2 Wine host

- Provide the Windows object manager, registry, files, synchronization, threads,
  and PE loading.
- Run the `wineserver` event loop in an embedded thread for the MVP.
- Translate Win32 windowing into UIKit through a new `winios.drv`.
- Expose Metal layers and MoltenVK surfaces to graphics DLLs.
- Keep all Darwin syscalls in the native ARM64 unix libraries.

### 3.3 WoW64 bridge

- Guest x86-64 `ntdll` issues `syscall`.
- FEX's `SyscallHandler` forwards to Wine's WoW64 dispatch.
- Wine's host ARM64 `ntdll` performs the operation.
- No Linux syscall layer exists in this path.

FEX's Windows/WOW64 backend is the reference for this interface; it already
forwards to `Wow64SystemServiceEx` and `__wine_unix_call_dispatcher`.

### 3.4 Graphics

- D3D10/11 guest DLLs from DXMT call `winemetal` in the native side.
- `winemetal` operates on a `CAMetalLayer` owned by `winios.drv`.
- Vulkan guest DLL from Wine calls MoltenVK in the native side.
- MoltenVK presents into the same kind of layer through
  `VK_EXT_metal_surface`.

No IOSurface round-trip is needed in the single-process MVP; unified memory
allows shared buffers directly.

## 4. Process model

### MVP (single process)

- iOS process = one Wine "server" + one Windows process.
- `CreateProcess` for the main process is replaced by in-process startup.
- Child process creation returns `STATUS_NOT_SUPPORTED` with a logged reason.
- `wineserver` runs as a thread and communicates over an in-process socket pair.
- No `fork`, no `exec`, no `posix_spawn` in the runtime path.

### Later (multi-process, research)

A true multi-process model requires either:

1. Apple allowing process creation (not expected), or
2. software process virtualization: multiple guest address spaces and Wine
   process objects inside one iOS process, with FEX contexts per process and a
   rewritten server/thread model.

Option 2 is a research project, not an MVP feature. It is not claimed here.

## 5. Threading model

- The UIKit main thread owns the app lifecycle and window creation.
- The Wine server thread runs its event loop.
- Each Windows thread becomes a pthread on Darwin with FEX thread state.
- FEX JIT writes are serialized per code buffer; the JIT write scope is
  per-thread on Apple Silicon.
- Graphics submission happens on Wine thread(s) and synchronizes through Metal
  command buffers and fences.

Invariants:

- No thread blocks indefinitely while holding the JIT write-protection scope.
- Signal handlers never take a lock that a faulting thread could hold.
- The server thread is never required for a thread to handle its own signal.

## 6. Address-space layout (target)

| Region | Owner | Notes |
| --- | --- | --- |
| Low 4 GiB | guest images / Wine | Some legacy applications require low addresses. |
| Guest PE images | Wine + FEX | Reserved by Wine, executed under FEX. |
| FEX code cache | FEXCore | `MAP_JIT`, bounded, persistent disk cache. |
| FEX data / block lookup | FEXCore | Bounded, reclaimable. |
| Wine heaps | Wine | Guest-visible 64-bit heap. |
| Metal buffers / textures | DXMT / MoltenVK | Unified memory, shared/private storage. |
| Stacks | Wine / pthread | Guard pages; jetsam-aware. |

Exact ranges are determined at startup to avoid the dyld shared cache and the
JIT region. FEX's 64-bit allocator already supports host-provided page size and
fixed-address reservations.

## 7. Boot sequence

1. UIKit `main` starts.
2. Host services initialize: page size, JIT capability probe, memory telemetry.
3. If `MAP_JIT` is unavailable, show a descriptive error and stop.
4. Wine host initializes its unix side and starts the embedded server thread.
5. Wine loads the guest executable and the x86-64 builtin DLLs.
6. FEXCore initializes with a Wine `SyscallHandler` and a Darwin
   `SignalDelegator`.
7. Graphics unix libraries initialize lazily when the guest first requests D3D
   or Vulkan.
8. The guest entry point runs on a FEX-managed thread.

## 8. Shutdown

- Guest process exit stops threads through Wine's normal termination path.
- The embedded server thread is signaled and joined.
- FEX disk cache writers are flushed and closed.
- Metal resources are released before the app enters the background.

## 9. Observability boundaries

Every boundary gets counters and timings:

| Boundary | Metrics |
| --- | --- |
| FEX frontend | guest blocks decoded, cache hits/misses |
| FEX JIT | bytes emitted, compile time, code cache size |
| Syscall bridge | calls per service, time in host ntdll |
| Wine | threads, handles, virtual memory committed |
| DXMT | resources, bytes, shader compiles, cache hits |
| MoltenVK | pipelines, descriptor sets, pipeline cache hits |
| Metal | command buffers, GPU time, drawable wait time |
| Process | RSS, peak RSS, CPU time, jetsam pressure |
