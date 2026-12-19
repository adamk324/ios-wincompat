// SPDX-License-Identifier: MIT
#include "wincompat/host/Metrics.h"

#include <chrono>
#include <sstream>

namespace wincompat::host {
namespace {

std::uint64_t NowNanoseconds() noexcept {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::nanoseconds>(
          std::chrono::steady_clock::now().time_since_epoch())
          .count());
}

} // namespace

Metrics& Metrics::Instance() noexcept {
  static Metrics metrics;
  return metrics;
}

void Metrics::Reset() noexcept {
  jit_bytes_allocated_.store(0, std::memory_order_relaxed);
  jit_compile_ns_.store(0, std::memory_order_relaxed);
  jit_cache_hits_.store(0, std::memory_order_relaxed);
  jit_cache_misses_.store(0, std::memory_order_relaxed);
  shader_compile_ns_.store(0, std::memory_order_relaxed);
  shader_cache_hits_.store(0, std::memory_order_relaxed);
  shader_cache_misses_.store(0, std::memory_order_relaxed);
  graphics_allocations_.store(0, std::memory_order_relaxed);
  graphics_bytes_allocated_.store(0, std::memory_order_relaxed);
  frames_.store(0, std::memory_order_relaxed);
  frame_ns_.store(0, std::memory_order_relaxed);
}

void Metrics::AddJitBytes(std::uint64_t bytes) noexcept {
  jit_bytes_allocated_.fetch_add(bytes, std::memory_order_relaxed);
}

void Metrics::AddJitCompileTime(std::uint64_t ns) noexcept {
  jit_compile_ns_.fetch_add(ns, std::memory_order_relaxed);
}

void Metrics::RecordJitCacheHit() noexcept {
  jit_cache_hits_.fetch_add(1, std::memory_order_relaxed);
}

void Metrics::RecordJitCacheMiss() noexcept {
  jit_cache_misses_.fetch_add(1, std::memory_order_relaxed);
}

void Metrics::AddShaderCompileTime(std::uint64_t ns) noexcept {
  shader_compile_ns_.fetch_add(ns, std::memory_order_relaxed);
}

void Metrics::RecordShaderCacheHit() noexcept {
  shader_cache_hits_.fetch_add(1, std::memory_order_relaxed);
}

void Metrics::RecordShaderCacheMiss() noexcept {
  shader_cache_misses_.fetch_add(1, std::memory_order_relaxed);
}

void Metrics::RecordGraphicsAllocation(std::uint64_t bytes) noexcept {
  graphics_allocations_.fetch_add(1, std::memory_order_relaxed);
  graphics_bytes_allocated_.fetch_add(bytes, std::memory_order_relaxed);
}

void Metrics::RecordFrame(std::uint64_t ns) noexcept {
  frames_.fetch_add(1, std::memory_order_relaxed);
  frame_ns_.fetch_add(ns, std::memory_order_relaxed);
}

MetricsSnapshot Metrics::Snapshot() const noexcept {
  MetricsSnapshot snapshot;
  snapshot.jit_bytes_allocated =
      jit_bytes_allocated_.load(std::memory_order_relaxed);
  snapshot.jit_compile_ns = jit_compile_ns_.load(std::memory_order_relaxed);
  snapshot.jit_cache_hits = jit_cache_hits_.load(std::memory_order_relaxed);
  snapshot.jit_cache_misses = jit_cache_misses_.load(std::memory_order_relaxed);
  snapshot.shader_compile_ns =
      shader_compile_ns_.load(std::memory_order_relaxed);
  snapshot.shader_cache_hits =
      shader_cache_hits_.load(std::memory_order_relaxed);
  snapshot.shader_cache_misses =
      shader_cache_misses_.load(std::memory_order_relaxed);
  snapshot.graphics_allocations =
      graphics_allocations_.load(std::memory_order_relaxed);
  snapshot.graphics_bytes_allocated =
      graphics_bytes_allocated_.load(std::memory_order_relaxed);
  snapshot.frames = frames_.load(std::memory_order_relaxed);
  snapshot.frame_ns = frame_ns_.load(std::memory_order_relaxed);
  snapshot.memory = QueryMemoryStats();
  snapshot.cpu = QueryProcessCpuTime();
  return snapshot;
}

std::string Metrics::ToJson() const {
  const MetricsSnapshot snapshot = Snapshot();
  std::ostringstream out;
  out << '{'
      << "\"jit\":{"
      << "\"bytes_allocated\":" << snapshot.jit_bytes_allocated << ','
      << "\"compile_ns\":" << snapshot.jit_compile_ns << ','
      << "\"cache_hits\":" << snapshot.jit_cache_hits << ','
      << "\"cache_misses\":" << snapshot.jit_cache_misses << "},"
      << "\"shader\":{"
      << "\"compile_ns\":" << snapshot.shader_compile_ns << ','
      << "\"cache_hits\":" << snapshot.shader_cache_hits << ','
      << "\"cache_misses\":" << snapshot.shader_cache_misses << "},"
      << "\"graphics\":{"
      << "\"allocations\":" << snapshot.graphics_allocations << ','
      << "\"bytes_allocated\":" << snapshot.graphics_bytes_allocated << "},"
      << "\"frames\":{"
      << "\"count\":" << snapshot.frames << ','
      << "\"total_ns\":" << snapshot.frame_ns << "},"
      << "\"memory\":{"
      << "\"resident_bytes\":" << snapshot.memory.resident_bytes << ','
      << "\"peak_resident_bytes\":" << snapshot.memory.peak_resident_bytes
      << "},"
      << "\"cpu\":{"
      << "\"user_ns\":" << snapshot.cpu.user_ns << ','
      << "\"system_ns\":" << snapshot.cpu.system_ns << "}"
      << '}';
  return out.str();
}

ScopedTimer::ScopedTimer(std::atomic<std::uint64_t>& counter) noexcept
    : counter_{counter}, start_ns_{NowNanoseconds()} {}

ScopedTimer::~ScopedTimer() {
  counter_.fetch_add(NowNanoseconds() - start_ns_, std::memory_order_relaxed);
}

} // namespace wincompat::host
