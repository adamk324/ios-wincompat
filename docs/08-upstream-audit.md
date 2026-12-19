# Upstream Audit Evidence

- Audit date: 2026-12-19
- Method: `git clone --depth 1` of upstream repositories into a temporary
  directory, then source inspection. Wine used a sparse checkout of the relevant
  directories (`dlls/ntdll`, `dlls/win32u`, `dlls/winevulkan`,
  `dlls/winemac.drv`, `server`, `libs`, `loader`, `include`, `tools/winebuild`).
- No existing iOS compatibility project was cloned or consulted.

## 1. Pinned revisions

| Project | Commit |
| --- | --- |
| FEX-Emu/FEX | `9e48af430ede0a47ed31fad0d76e1aebe8e1549e` |
| wine-mirror/wine | `c8cb72863a2413b76c292ed9f2bd79cfcd1ecb32` |
| 3Shain/dxmt | `f9bff574266e135291e00099de2268738b1f72ce` |
| KhronosGroup/MoltenVK | `5189f8de86ec365860f63bf1da736815cfaea5cd` |

These are audit references. The dependency manifest will pin them explicitly
when components are fetched by CI.

## 2. FEX findings

### 2.1 Platform support

`FEX/CMakeLists.txt`:

```cmake
elseif (NOT (WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux"))
  message(FATAL_ERROR "Unsupported system type ${CMAKE_SYSTEM_NAME}."
    " FEX only supports Linux and Windows.")
endif()
```

Darwin is not accepted by the top-level build.

### 2.2 Core vs Linux environment

`Source/Tools/LinuxEmulation/` contains the Linux syscall emulation, VDSO
emulation, and GDB server. `FEXServer` and `FEXInterpreter` are separate tools.
FEXCore itself lives under `FEXCore/`.

### 2.3 Host memory seam

`FEXCore/include/FEXCore/Utils/AllocatorHooks.h` defines:

- `VirtualAlloc`, `VirtualFree`, `VirtualDontNeed`, `VirtualProtect` with
  `_WIN32` and POSIX implementations.
- POSIX uses `mmap`/`mprotect`; Windows uses `VirtualAlloc`/`VirtualProtect`.
- No `MAP_JIT` or `pthread_jit_write_protect_np` handling exists.

### 2.4 Wine embedding precedent

`Source/Windows/WOW64/Module.cpp` defines `WowSyscallHandler`:

```cpp
class WowSyscallHandler : public FEXCore::HLE::SyscallHandler, ...
```

and forwards guest calls:

```cpp
ReturnRAX = static_cast<uint32_t>(Wow64SystemServiceEx(...));
...
ReturnRAX = static_cast<uint32_t>(WineUnixCall(StackArgs->Handle, StackArgs->ID, ...));
```

It also locates `__wine_unix_call_dispatcher` in Wine's `ntdll.dll` and uses
`wine_builtin.bin` to mark builtin DLLs. This is direct evidence that FEXCore
can be embedded into Wine with a syscall handler rather than running the FEX
Linux environment.

### 2.5 No interpreter backend

`FEXCore/Source/Interface/Core/Interpreter/` contains `InterpreterOps.h` and a
`Fallbacks/` directory, not a complete CPU interpreter. The JIT is required.

### 2.6 Persistent cache

`FEXCore/Source/Interface/Core/DiskCache.cpp` implements a disk cache with a
`FileMapperFunc` (`SetFileMapper`), used on Windows through Wine's unixlib. This
is reusable on Darwin with a direct file mapping.

### 2.7 TSO and CPU index

- `prctl(PR_SET_MEM_MODEL_TSO)` is the Linux hardware-TSO path.
- `SupportsCPUIndexInTPIDRRO` controls use of `TPIDRRO_EL0` for CPU index.
- Fallbacks exist when these are false, at a performance cost.

### 2.8 Page size

`FEXCore/include/FEXCore/Utils/TypeDefines.h` fixes the guest/internal page size
at 4096 bytes. `SetupHooks(size_t PageSize)` accepts the host page size, which
Apple Silicon sets to 16384.

## 3. Wine findings

### 3.1 macOS support

Wine has extensive `__APPLE__` code in `dlls/ntdll/unix/virtual.c`, thread and
signal handling, and a Cocoa driver (`dlls/winemac.drv`). `winemac.drv` already
creates `CAMetalLayer`-backed views for Metal swapchains.

### 3.2 Process creation

`dlls/ntdll/unix/process.c`, `spawn_process`:

```c
if (!(pid = fork()))  /* child */
{
    if (!(pid = fork()))  /* grandchild */
    {
        ...
        exec_wineloader( argv, socketfd, pe_info );
```

`dlls/ntdll/unix/loader.c` also execs `wineserver`.

This is incompatible with the iOS sandbox. A single-process design with an
embedded server is required.

### 3.3 JIT memory

A search for `MAP_JIT` and `pthread_jit` across the audited Wine tree found no
runtime use (only an unrelated `dbghelp.h` constant). iOS requires JIT-aware
mappings.

### 3.4 WoW64

`configure.ac` supports `--enable-archs` including `arm64ec`, and the tree
contains `dlls/wow64`, `dlls/wow64cpu`, and `dlls/wow64win`. This is the
interface FEX's Windows backend uses.

## 4. DXMT findings

### 4.1 Scope

`README.md`: "A Metal-based translation layer for Direct3D 11 and 10 which
allows running 3D applications on macOS using Wine."

`src/` contains `d3d10`, `d3d11`, `d3d12`, `dxgi`, `dxmt`, `winemetal`,
`airconv`, `nativemetal`, and `nvapi`/`nvngx` components.

### 4.2 Presentation

`src/d3d11/d3d11_swapchain.cpp`:

```cpp
native_view_ = WMT::CreateMetalViewFromHWND((intptr_t)hWnd, pDevice->GetMTLDevice(), layer_weak_);
```

The Metal layer comes from Wine's display driver, not from DXMT itself.

### 4.3 macOS-only storage modes

`src/dxmt/dxmt_texture.cpp`, `dxmt_buffer.cpp`,
`d3d11_resource_helper.cpp`, `dxmt_resource_initializer.cpp`, and
`dxmt_command_queue.cpp` request `WMTResourceStorageModeManaged`. That enum maps
to `MTLResourceStorageModeManaged`, which iOS does not provide.

### 4.4 Build target

`meson.build` invokes:

```python
xcrun -sdk macosx metal ...
xcrun -sdk macosx metallib ...
```

An iOS build needs `-sdk iphoneos` (device) or `iphonesimulator`.

### 4.5 GPU family checks

`src/dxmt/dxmt_format.cpp` contains `WMTGPUFamilyMac2` branches, while other
paths check `WMTGPUFamilyApple7/8/9`. iOS reports Apple families.

## 5. MoltenVK findings

`README.md` states that MoltenVK is a Vulkan 1.4 implementation on Metal for
macOS, iOS, tvOS, and visionOS, using only public Apple APIs. It is the
recommended Vulkan-on-Metal option for iOS after Khronos deprecated MoltenVK in
favor of a macOS-focused implementation.

## 6. What this audit did not establish

- No code was compiled for iOS during the audit.
- No FEX, Wine, DXMT, or MoltenVK component was run on an iPhone.
- The exact JIT entitlement obtainable by a developer account was not verified
  against Apple's signing service.
- DXMT's complete iOS feature compatibility was not exhaustively enumerated;
  only the concrete macOS assumptions above were identified.
- Wine's server could not be tested in-process; that is a design proposal that
  must be implemented and measured.

## 7. Reproduction commands

```sh
git clone --depth 1 https://github.com/FEX-Emu/FEX.git
git clone --depth 1 https://github.com/3Shain/dxmt.git
git clone --depth 1 https://github.com/KhronosGroup/MoltenVK.git
git clone --depth 1 --filter=blob:none --sparse https://github.com/wine-mirror/wine.git
git -C wine sparse-checkout set dlls/ntdll dlls/win32u dlls/winevulkan \
  dlls/winemac.drv server libs loader include tools/winebuild
git -C FEX rev-parse HEAD
git -C wine rev-parse HEAD
git -C dxmt rev-parse HEAD
git -C MoltenVK rev-parse HEAD
```
