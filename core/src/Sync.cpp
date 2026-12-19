// SPDX-License-Identifier: MIT
#include "wincompat/host/Sync.h"

#include <array>
#include <condition_variable>
#include <cstdint>
#include <mutex>

namespace wincompat::host {
namespace {

constexpr std::size_t kBucketCount = 64;

struct WaitBucket {
  std::mutex mutex;
  std::condition_variable condition;
};

std::array<WaitBucket, kBucketCount>& Buckets() {
  static std::array<WaitBucket, kBucketCount> buckets;
  return buckets;
}

WaitBucket& BucketFor(const std::atomic<std::uint32_t>& address) {
  const auto index =
      (reinterpret_cast<std::uintptr_t>(&address) >> 3) % kBucketCount;
  return Buckets()[index];
}

} // namespace

void WaitAddress::Wait(std::atomic<std::uint32_t>& address,
                       std::uint32_t expected) noexcept {
  address.wait(expected);
}

bool WaitAddress::WaitFor(std::atomic<std::uint32_t>& address,
                          std::uint32_t expected,
                          std::chrono::nanoseconds timeout) noexcept {
  if (address.load(std::memory_order_acquire) != expected) {
    return true;
  }

  WaitBucket& bucket = BucketFor(address);
  std::unique_lock lock{bucket.mutex};
  return bucket.condition.wait_for(lock, timeout, [&address, expected] {
    return address.load(std::memory_order_acquire) != expected;
  });
}

void WaitAddress::WakeOne(std::atomic<std::uint32_t>& address) noexcept {
  address.notify_one();

  WaitBucket& bucket = BucketFor(address);
  {
    std::lock_guard lock{bucket.mutex};
  }
  bucket.condition.notify_one();
}

void WaitAddress::WakeAll(std::atomic<std::uint32_t>& address) noexcept {
  address.notify_all();

  WaitBucket& bucket = BucketFor(address);
  {
    std::lock_guard lock{bucket.mutex};
  }
  bucket.condition.notify_all();
}

} // namespace wincompat::host
