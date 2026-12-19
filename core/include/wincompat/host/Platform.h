// SPDX-License-Identifier: MIT
#pragma once

#include <cstddef>
#include <cstdint>

namespace wincompat::host {

/// Resident-memory information for the current process.
struct MemoryStats {
  std::uint64_t resident_bytes{};
  std::uint64_t peak_resident_bytes{};
};

/// User and system CPU time consumed by the current process.
struct CpuTime {
  std::uint64_t user_ns{};
  std::uint64_t system_ns{};
};

/// Host virtual-memory page size. Apple Silicon reports 16384.
std::size_t PageSize() noexcept;

/// Current and peak resident set size. Returns zeros if unavailable.
MemoryStats QueryMemoryStats() noexcept;

/// Process CPU time. Returns zeros if unavailable.
CpuTime QueryProcessCpuTime() noexcept;

} // namespace wincompat::host
