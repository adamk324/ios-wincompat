// SPDX-License-Identifier: MIT
#include "wincompat/host/VirtualMemory.h"

#include "wincompat/host/Platform.h"

#include <cstdint>
#include <utility>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>

#include <cerrno>
#endif

#if defined(__APPLE__)
#include <TargetConditionals.h>
#include <libkern/OSCacheControl.h>
#include <pthread.h>
#endif

namespace wincompat::host {
namespace {

#if !defined(_WIN32)
#if defined(__APPLE__)
constexpr int kMapAnonymous = MAP_ANON;
#else
constexpr int kMapAnonymous = MAP_ANONYMOUS;
#endif
#endif

bool RangeValid(const void* base, std::size_t total, std::size_t offset,
                std::size_t size) noexcept {
  return base != nullptr && offset <= total && size <= total - offset;
}

#if defined(_WIN32)
DWORD ToWin32Protection(MemoryAccess access) noexcept {
  switch (access) {
  case MemoryAccess::None:
    return PAGE_NOACCESS;
  case MemoryAccess::Read:
    return PAGE_READONLY;
  case MemoryAccess::ReadWrite:
    return PAGE_READWRITE;
  case MemoryAccess::ReadExecute:
    return PAGE_EXECUTE_READ;
  case MemoryAccess::ReadWriteExecute:
    return PAGE_EXECUTE_READWRITE;
  }
  return PAGE_NOACCESS;
}
#else
int ToPosixProtection(MemoryAccess access) noexcept {
  switch (access) {
  case MemoryAccess::None:
    return PROT_NONE;
  case MemoryAccess::Read:
    return PROT_READ;
  case MemoryAccess::ReadWrite:
    return PROT_READ | PROT_WRITE;
  case MemoryAccess::ReadExecute:
    return PROT_READ | PROT_EXEC;
  case MemoryAccess::ReadWriteExecute:
    return PROT_READ | PROT_WRITE | PROT_EXEC;
  }
  return PROT_NONE;
}
#endif

// The JIT write-protect toggle is a macOS-only API. The iOS SDK marks it
// unavailable; on iOS an entitled MAP_JIT mapping is written directly.
#if defined(__APPLE__) && (defined(__aarch64__) || defined(_M_ARM64)) &&      \
    TARGET_OS_OSX
thread_local int g_jit_write_scope_depth = 0;

bool JitWriteProtectSupported() noexcept {
  static const bool supported =
      ::pthread_jit_write_protect_supported_np() != 0;
  return supported;
}
#endif

} // namespace

JitCapability QueryJitCapability() noexcept {
  JitCapability result{};

#if defined(__APPLE__)
  const std::size_t page = PageSize();
  void* probe = ::mmap(nullptr, page, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | kMapAnonymous | MAP_JIT, -1, 0);
  if (probe != MAP_FAILED) {
    result.map_jit_supported = true;
    ::munmap(probe, page);
  } else {
    result.last_error = errno;
  }

#if (defined(__aarch64__) || defined(_M_ARM64)) && TARGET_OS_OSX
  result.write_protect_toggle_supported = JitWriteProtectSupported();
#endif
#else
  // Windows and Linux have no MAP_JIT gate. Executable memory is still
  // subject to platform policy (for example iOS is handled above).
  result.map_jit_supported = true;
#endif

  return result;
}

JitWriteScope::JitWriteScope() noexcept {
#if defined(__APPLE__) && (defined(__aarch64__) || defined(_M_ARM64)) &&      \
    TARGET_OS_OSX
  if (JitWriteProtectSupported()) {
    if (g_jit_write_scope_depth++ == 0) {
      ::pthread_jit_write_protect_np(0);
    }
  }
#endif
}

JitWriteScope::~JitWriteScope() {
#if defined(__APPLE__) && (defined(__aarch64__) || defined(_M_ARM64)) &&      \
    TARGET_OS_OSX
  if (JitWriteProtectSupported()) {
    if (--g_jit_write_scope_depth == 0) {
      ::pthread_jit_write_protect_np(1);
    }
  }
#endif
}

void FlushInstructionCache(void* address, std::size_t size) noexcept {
  if (address == nullptr || size == 0) {
    return;
  }

#if defined(_WIN32)
  ::FlushInstructionCache(::GetCurrentProcess(), address, size);
#elif defined(__APPLE__)
  ::sys_icache_invalidate(address, size);
#else
  auto* begin = static_cast<char*>(address);
  __builtin___clear_cache(begin, begin + size);
#endif
}

VirtualArena::~VirtualArena() { Release(); }

VirtualArena::VirtualArena(VirtualArena&& other) noexcept
    : base_{std::exchange(other.base_, nullptr)},
      size_{std::exchange(other.size_, 0)},
      jit_{std::exchange(other.jit_, false)} {}

VirtualArena& VirtualArena::operator=(VirtualArena&& other) noexcept {
  if (this != &other) {
    Release();
    base_ = std::exchange(other.base_, nullptr);
    size_ = std::exchange(other.size_, 0);
    jit_ = std::exchange(other.jit_, false);
  }
  return *this;
}

std::optional<VirtualArena> VirtualArena::Reserve(std::size_t size, bool jit,
                                                  void* hint) noexcept {
  if (size == 0) {
    return std::nullopt;
  }

  const std::size_t page = PageSize();
  size = ((size + page - 1) / page) * page;

  VirtualArena arena;
  arena.size_ = size;
  arena.jit_ = jit;

#if defined(_WIN32)
  arena.base_ = ::VirtualAlloc(hint, size, MEM_RESERVE, PAGE_NOACCESS);
  if (arena.base_ == nullptr) {
    return std::nullopt;
  }
#else
  int flags = MAP_PRIVATE | kMapAnonymous;
#if defined(__APPLE__)
  if (jit) {
    flags |= MAP_JIT;
  }
#endif
  (void)hint;
  void* base = ::mmap(nullptr, size, PROT_NONE, flags, -1, 0);
  if (base == MAP_FAILED) {
    return std::nullopt;
  }
  arena.base_ = base;
#endif

  return arena;
}

bool VirtualArena::Commit(std::size_t offset, std::size_t size,
                          MemoryAccess access) noexcept {
  if (!RangeValid(base_, size_, offset, size)) {
    return false;
  }
  if (size == 0) {
    return true;
  }

#if defined(_WIN32)
  const DWORD protection = ToWin32Protection(access);
  return ::VirtualAlloc(static_cast<char*>(base_) + offset, size, MEM_COMMIT,
                        protection) != nullptr;
#else
  return ::mprotect(static_cast<char*>(base_) + offset, size,
                    ToPosixProtection(access)) == 0;
#endif
}

bool VirtualArena::Protect(std::size_t offset, std::size_t size,
                           MemoryAccess access) noexcept {
  if (!RangeValid(base_, size_, offset, size)) {
    return false;
  }
  if (size == 0) {
    return true;
  }

#if defined(_WIN32)
  DWORD old_protection = 0;
  return ::VirtualProtect(static_cast<char*>(base_) + offset, size,
                          ToWin32Protection(access),
                          &old_protection) != 0;
#else
  return ::mprotect(static_cast<char*>(base_) + offset, size,
                    ToPosixProtection(access)) == 0;
#endif
}

bool VirtualArena::Decommit(std::size_t offset, std::size_t size) noexcept {
  if (!RangeValid(base_, size_, offset, size)) {
    return false;
  }
  if (size == 0) {
    return true;
  }

#if defined(_WIN32)
  return ::VirtualFree(static_cast<char*>(base_) + offset, size,
                       MEM_DECOMMIT) != 0;
#else
  void* target = static_cast<char*>(base_) + offset;
  int flags = MAP_FIXED | MAP_PRIVATE | kMapAnonymous;
#if defined(__APPLE__)
  if (jit_) {
    flags |= MAP_JIT;
  }
#endif
  void* result = ::mmap(target, size, PROT_NONE, flags, -1, 0);
  if (result != MAP_FAILED) {
    return true;
  }
  // If replacing the mapping is not permitted, at least revoke access.
  return ::mprotect(target, size, PROT_NONE) == 0;
#endif
}

void VirtualArena::Release() noexcept {
  if (base_ == nullptr) {
    return;
  }

#if defined(_WIN32)
  ::VirtualFree(base_, 0, MEM_RELEASE);
#else
  ::munmap(base_, size_);
#endif

  base_ = nullptr;
  size_ = 0;
  jit_ = false;
}

} // namespace wincompat::host
