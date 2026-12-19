# FEX to Darwin Integration

This document describes exactly what must change to run FEXCore inside a Wine
process on iOS. It is based on the audited FEX revision
`9e48af430ede0a47ed31fad0d76e1aebe8e1549e`.

## 1. What is reused

- `FEXCore` JIT: frontend, IR, passes, AArch64 emitter, dispatcher, block lookup.
- `FEXCore` thread context and code cache.
- Minimal `Source/Common` pieces needed for configuration and logging.
- The Wine embedding model demonstrated by FEX's `Source/Windows/WOW64` and
  `Source/Windows/ARM64EC` modules, but re-implemented for Darwin.

## 2. What is not reused

- `Source/Tools/LinuxEmulation` (Linux syscall table and handlers).
- `FEXServer`, `FEXInterpreter`, rootfs fetching, binfmt_misc.
- Any Linux seccomp, `/proc`, `memfd`, `pidfd`, or `epoll` dependency in the
  runtime path.

The Linux syscall layer is replaced by Wine's WoW64 service dispatch.

## 3. Host seam inventory

| Seam | Current upstream location | Current behavior | Required Darwin behavior |
| --- | --- | --- | --- |
| Executable memory allocation | `FEXCore/include/FEXCore/Utils/AllocatorHooks.h` | `VirtualAlloc` on Windows, `mmap` on POSIX | `mmap` with `MAP_JIT` on Darwin when JIT is required; probe entitlement at startup. |
| Protection changes | same | `VirtualProtect` / `mprotect` | `mprotect`; on macOS arm64 also toggle the JIT write scope. The iOS SDK does not expose the toggle, so entitled `MAP_JIT` mappings are written directly. |
| Code writes | FEX JIT emit paths | Plain stores into code buffer | Wrap in a per-thread JIT write scope; `sys_icache_invalidate` before execution. |
| Fault delivery | `FEXCore/include/FEXCore/Core/SignalDelegator.h` (interface) | Host implements it | Darwin `sigaction` glue; translate `ucontext_t`; chain to Wine handlers. |
| Guest system calls | `FEXCore/include/FEXCore/HLE/SyscallHandler.h` (interface) | Linux or Windows implementations | Wine WoW64: forward to `Wow64SystemServiceEx` / `__wine_unix_call_dispatcher`. |
| Code invalidation | `SyscallHandler::InvalidateGuestCodeRange` | Host-specific | Wine memory-protection notifications + FEX invalidation tracker. |
| Disk cache file mapping | `FEXCore/Source/Interface/Core/DiskCache.cpp` | POSIX `mmap` / Win32 file mapping | Darwin `mmap` of files in the app cache container, bounded size. |
| CPU index (`RDPID`/`RDTSCP`) | `HostFeatures.SupportsCPUIndexInTPIDRRO` | `prctl` on Linux, Wine unixlib on Windows | Set false; use FEX's TLS fallback. |
| Hardware TSO | `prctl(PR_SET_MEM_MODEL_TSO)` | Linux only | Not available; use atomic TSO emulation and measure. |
| Page size | `SetupHooks(PageSize)` | 4 KiB typical | Pass 16 KiB host page size on Apple Silicon; keep FEX 4 KiB guest pages. |

## 4. Memory and JIT design

### 4.1 Regions

```
MAP_JIT code arena (reserved, bounded)
  [ code buffer 0 ][ code buffer 1 ] ... [ guard pages ]
MAP_JIT data arena (optional; only if executable)
  [ block lookup tables ][ relocations ]
non-JIT guest memory
  [ PE images ][ heap ][ stacks ]
```

### 4.2 Write protocol

1. Acquire the per-code-buffer JIT lock (FEX already serializes writes).
2. Enter the JIT write scope. On Apple Silicon macOS this calls
   `pthread_jit_write_protect_np(0)`; on iOS the SDK does not expose that API,
   so the scope is a no-op and the entitled `MAP_JIT` mapping is written
   directly.
3. Emit instructions.
4. Invalidate the instruction cache for the written range.
5. Leave the scope (restore the previous write-protect state on macOS).
6. Publish the block through FEX's atomic lookup.

No guest thread may execute a block before step 6.

### 4.3 Entitlement failure

If `MAP_JIT` fails with `EPERM`, the runtime:

- does not attempt an insecure RWX fallback,
- reports the exact entitlement requirement in the UI and logs,
- exits the emulation subsystem cleanly.

This is a deliberate correctness and security decision.

## 5. Signal and exception integration

Darwin delivers guest faults (SIGSEGV, SIGBUS, SIGILL, SIGTRAP) to the process.
Wine also installs handlers for its own exception machinery.

Required design:

- FEX installs a handler that first asks: is the fault address or PC inside a
  FEX code buffer or guest mapping?
- If yes, FEX handles it: SMC invalidation, unaligned access emulation, or guest
  exception injection through the `SyscallHandler`.
- If no, it chains to the handler that was installed before FEX.
- FEX must never call into non-async-signal-safe Wine code from the signal
  handler. Guest exception delivery is deferred to a safe point.
- Darwin's `ucontext_t` (`uc_mcontext->__ss.__pc`, `__sp`, register array) must
  be translated into FEX's expected context structure.

Open item: whether to use BSD signals or Mach exception ports for the primary
fault path. Wine already uses Mach ports in places; a Mach-based FEX handler may
compose better but is more work. The MVP uses BSD signals with chaining.

## 6. Thread and TLS integration

- Each Wine thread that executes guest code gets a FEX `InternalThreadState`.
- FEX is initialized/registered from the Wine thread creation path.
- Per-thread data uses `pthread_getspecific` or a dedicated TLS slot, not
  `TPIDRRO_EL0`.
- The JIT write-scope depth is thread-local.
- Thread exit must flush pending disk-cache writes and unregister the FEX state.

## 7. Syscall bridge

The FEX `SyscallHandler` is the only path from guest `syscall` to the host.

```
guest x86-64 syscall
  -> FEX dispatcher
  -> WinSyscallHandler::HandleSyscall
  -> Wow64SystemServiceEx(service, args)      [Wine, host ARM64]
  -> ntdll (ARM64) -> Darwin syscall / emulation
```

Rules:

- No direct Darwin syscalls from FEX.
- No Linux syscall numbers are interpreted.
- Unsupported services return a Windows status code and are counted.
- The bridge is instrumented per service ID (count and time).

## 8. Code cache and disk cache

- In-memory code cache is bounded and configurable.
- The disk cache stores translated blocks keyed by guest code hash and FEX
  version, with a bounded size and LRU pruning.
- Cache location: `Library/Caches/<bundle-id>/fex` (purgeable, not backed up).
- Cache writes occur on a background thread and are flushed on backgrounding.
- Invalid or mismatched cache entries are discarded, never trusted.

## 9. Build integration

Implemented:

- `scripts/fetch-fex.sh` fetches FEX at the pinned commit and initializes only
  the submodules required by a FEXCore-only build.
- `patches/fex/0001-darwin-fexcore.patch` contains the documented Darwin
  changes (17 files at the time of writing). It adds a `FEXCORE_ONLY` build
  mode, a Darwin host-allocation path, Darwin replacements for Linux-only
  primitives, and excludes FEX's Linux 64-bit allocator from Darwin builds.
- CI job `fexcore-darwin` builds `libFEXCore.a` for macOS x86_64 and for iOS
  arm64, then verifies both with `lipo` and uploads them as artifacts.

Planned:

- CMake target: `fexcore_darwin` (static library) built from upstream FEXCore
  plus our `fex_darwin` host glue.
- FEX's top-level platform gate is bypassed by consuming FEXCore as a
  subdirectory with a documented patch, or by a thin CMake wrapper that builds
  only the required sources.
- Upstream modifications are kept as minimal, documented patches under
  `patches/fex/`, with a pin and a rationale per patch.
- No FEX Linux tools are built for iOS.

## 10. Milestones and exit criteria

| Milestone | Deliverable | Exit criterion |
| --- | --- | --- |
| F1 | FEXCore compiles for iOS arm64 | `libfexcore_darwin.a` builds in CI with no Linux sources. |
| F2 | Host allocator/JIT write scope | Unit test emits ARM64 code, executes it, and invalidates icache correctly. |
| F3 | Minimal x86-64 execution | A test guest block (mov/add/ret) runs under FEX on macOS arm64. |
| F4 | Wine syscall bridge | Guest `NtAllocateVirtualMemory` reaches Wine and returns success. |
| F5 | Wine process startup | A trivial x86-64 PE runs inside Wine with FEX. |
| F6 | Device validation | The same test passes on a physical iPhone with JIT entitlement. |

## 11. What is technically impossible without substantial change

- Running FEX on iOS without JIT authorization: impossible with the current
  upstream JIT-only design.
- Full multi-process Windows behavior on iOS: requires a rewritten process
  model as described in the architecture document.
- Using hardware TSO on Darwin: no supported interface was found; a private
  interface would have to be documented explicitly and is not planned.

These are stated as constraints, not silently replaced with different
technologies.
