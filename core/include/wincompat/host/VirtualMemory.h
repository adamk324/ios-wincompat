// SPDX-License-Identifier: MIT
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

namespace wincompat::host {

enum class MemoryAccess : std::uint8_t {
  None,
  Read,
  ReadWrite,
  ReadExecute,
  ReadWriteExecute,
};

/// Result of probing whether the process can create JIT-capable mappings.
struct JitCapability {
  bool map_jit_supported{};
  bool write_protect_toggle_supported{};
  int last_error{};
};

/// Probes MAP_JIT and the Apple Silicon JIT write-protect toggle.
/// A failed probe on iOS normally means the JIT entitlement is missing.
JitCapability QueryJitCapability() noexcept;

/// Makes the current thread's JIT memory writable for its lifetime.
/// On Apple Silicon macOS this toggles pthread_jit_write_protect_np; nesting
/// is supported. The iOS SDK does not expose that toggle, so on iOS this is a
/// no-op and writes go directly to the MAP_JIT mapping (which requires the
/// JIT entitlement). On other platforms it is also a no-op.
class JitWriteScope {
public:
  JitWriteScope() noexcept;
  ~JitWriteScope();

  JitWriteScope(const JitWriteScope&) = delete;
  JitWriteScope& operator=(const JitWriteScope&) = delete;
};

/// Invalidates the instruction cache for a range that was just written.
void FlushInstructionCache(void* address, std::size_t size) noexcept;

/// A reserved virtual-address range that can be committed/protected in pieces.
/// The range is reserved but not committed on construction.
class VirtualArena {
public:
  VirtualArena() noexcept = default;
  ~VirtualArena();

  VirtualArena(VirtualArena&& other) noexcept;
  VirtualArena& operator=(VirtualArena&& other) noexcept;

  VirtualArena(const VirtualArena&) = delete;
  VirtualArena& operator=(const VirtualArena&) = delete;

  /// Reserves address space. If jit is true, the mapping is created with
  /// MAP_JIT on Darwin so it can later hold executable code.
  static std::optional<VirtualArena> Reserve(std::size_t size, bool jit = false,
                                            void* hint = nullptr) noexcept;

  bool Commit(std::size_t offset, std::size_t size, MemoryAccess access) noexcept;
  bool Protect(std::size_t offset, std::size_t size, MemoryAccess access) noexcept;
  bool Decommit(std::size_t offset, std::size_t size) noexcept;
  void Release() noexcept;

  void* base() const noexcept { return base_; }
  std::size_t size() const noexcept { return size_; }
  bool jit() const noexcept { return jit_; }
  explicit operator bool() const noexcept { return base_ != nullptr; }

private:
  void* base_{};
  std::size_t size_{};
  bool jit_{};
};

} // namespace wincompat::host
