// SPDX-License-Identifier: MIT
#pragma once

#include <atomic>
#include <cstdint>
#include <string>

#include "wincompat/host/Platform.h"

namespace wincompat::host {

/// Point-in-time snapshot of runtime counters plus process memory/CPU.
struct MetricsSnapshot {
  std::uint64_t jit_bytes_allocated{};
  std::uint64_t jit_compile_ns{};
  std::uint64_t jit_cache_hits{};
  std::uint64_t jit_cache_misses{};

  std::uint64_t shader_compile_ns{};
  std::uint64_t shader_cache_hits{};
  std::uint64_t shader_cache_misses{};

  std::uint64_t graphics_allocations{};
  std::uint64_t graphics_bytes_allocated{};

  std::uint64_t frames{};
  std::uint64_t frame_ns{};

  MemoryStats memory{};
  CpuTime cpu{};
};

/// Process-wide runtime metrics. All updates are lock-free atomics.
class Metrics {
public:
  static Metrics& Instance() noexcept;

  /// Clears counters. Intended for tests and for starting a new profiling run.
  void Reset() noexcept;

  void AddJitBytes(std::uint64_t bytes) noexcept;
  void AddJitCompileTime(std::uint64_t ns) noexcept;
  void RecordJitCacheHit() noexcept;
  void RecordJitCacheMiss() noexcept;

  void AddShaderCompileTime(std::uint64_t ns) noexcept;
  void RecordShaderCacheHit() noexcept;
  void RecordShaderCacheMiss() noexcept;

  void RecordGraphicsAllocation(std::uint64_t bytes) noexcept;

  void RecordFrame(std::uint64_t ns) noexcept;

  MetricsSnapshot Snapshot() const noexcept;
  std::string ToJson() const;

private:
  Metrics() = default;

  std::atomic<std::uint64_t> jit_bytes_allocated_{0};
  std::atomic<std::uint64_t> jit_compile_ns_{0};
  std::atomic<std::uint64_t> jit_cache_hits_{0};
  std::atomic<std::uint64_t> jit_cache_misses_{0};

  std::atomic<std::uint64_t> shader_compile_ns_{0};
  std::atomic<std::uint64_t> shader_cache_hits_{0};
  std::atomic<std::uint64_t> shader_cache_misses_{0};

  std::atomic<std::uint64_t> graphics_allocations_{0};
  std::atomic<std::uint64_t> graphics_bytes_allocated_{0};

  std::atomic<std::uint64_t> frames_{0};
  std::atomic<std::uint64_t> frame_ns_{0};
};

/// Adds elapsed monotonic time to a counter when it goes out of scope.
class ScopedTimer {
public:
  explicit ScopedTimer(std::atomic<std::uint64_t>& counter) noexcept;
  ~ScopedTimer();

  ScopedTimer(const ScopedTimer&) = delete;
  ScopedTimer& operator=(const ScopedTimer&) = delete;

private:
  std::atomic<std::uint64_t>& counter_;
  std::uint64_t start_ns_{};
};

} // namespace wincompat::host
