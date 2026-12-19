// SPDX-License-Identifier: MIT
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>

namespace wincompat::host {

/// Futex-like wait/wake on a 32-bit word.
///
/// Wait/Wake use the standard library's address-based wait, which maps to
/// futex on Linux, WaitOnAddress on Windows, and the Darwin ulock/address wait
/// in libc++ on Apple platforms. WaitFor adds a timeout using a bounded table
/// of condition variables; it is not on the hot path.
class WaitAddress {
public:
  static void Wait(std::atomic<std::uint32_t>& address,
                   std::uint32_t expected) noexcept;

  /// Returns true if the value changed, false on timeout.
  static bool WaitFor(std::atomic<std::uint32_t>& address,
                      std::uint32_t expected,
                      std::chrono::nanoseconds timeout) noexcept;

  static void WakeOne(std::atomic<std::uint32_t>& address) noexcept;
  static void WakeAll(std::atomic<std::uint32_t>& address) noexcept;
};

} // namespace wincompat::host
