// SPDX-License-Identifier: MIT
#include "wincompat/host/Metrics.h"
#include "wincompat/host/Platform.h"
#include "wincompat/host/Sync.h"
#include "wincompat/host/VirtualMemory.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <thread>

namespace {

struct SkipTest {
  std::string reason;
};

int g_failures = 0;
int g_skips = 0;

#define CHECK(condition)                                                       \
  do {                                                                         \
    if (!(condition)) {                                                        \
      throw std::runtime_error(std::string{__FILE__} + ":" +                    \
                               std::to_string(__LINE__) +                       \
                               ": CHECK failed: " #condition);                  \
    }                                                                          \
  } while (false)

#define REQUIRE(condition) CHECK(condition)
#define SKIP(reason) throw SkipTest{reason}

using TestFn = void (*)();
struct TestCase {
  const char* name;
  TestFn fn;
};

void TestPlatformStats() {
  const std::size_t page = wincompat::host::PageSize();
  CHECK(page >= 4096);
  CHECK((page & (page - 1)) == 0);

  const auto memory = wincompat::host::QueryMemoryStats();
  CHECK(memory.resident_bytes > 0);
  CHECK(memory.peak_resident_bytes >= memory.resident_bytes);

  const auto cpu = wincompat::host::QueryProcessCpuTime();
  CHECK(cpu.user_ns <= (1ull << 62));
  CHECK(cpu.system_ns <= (1ull << 62));
}

void TestVirtualArena() {
  using namespace wincompat::host;

  const std::size_t page = PageSize();
  auto arena = VirtualArena::Reserve(page * 2);
  REQUIRE(arena.has_value());
  CHECK(arena->size() == page * 2);
  CHECK(!arena->jit());

  CHECK(arena->Commit(0, page, MemoryAccess::ReadWrite));
  auto* bytes = static_cast<volatile std::uint8_t*>(arena->base());
  bytes[0] = 0xAB;
  CHECK(bytes[0] == 0xAB);

  CHECK(arena->Protect(0, page, MemoryAccess::Read));
  CHECK(arena->Decommit(0, page));

  CHECK(arena->Commit(page, page, MemoryAccess::ReadWrite));
  bytes[page] = 0xCD;
  CHECK(bytes[page] == 0xCD);

  VirtualArena moved{std::move(*arena)};
  CHECK(moved.base() != nullptr);
  CHECK(arena->base() == nullptr);

  moved.Release();
  CHECK(moved.base() == nullptr);
}

void TestJitExecution() {
  using namespace wincompat::host;

  const JitCapability capability = QueryJitCapability();
  if (!capability.map_jit_supported) {
    SKIP("MAP_JIT unavailable (errno " + std::to_string(capability.last_error) +
         "); a JIT entitlement is required on iOS");
  }

  const std::size_t page = PageSize();
  auto arena = VirtualArena::Reserve(page, true);
  REQUIRE(arena.has_value());
  CHECK(arena->jit());
  CHECK(arena->Commit(0, page, MemoryAccess::ReadWriteExecute));

  static const std::uint8_t kArm64Code[] = {
      0x40, 0x05, 0x80, 0x52, // mov w0, #42
      0xc0, 0x03, 0x5f, 0xd6, // ret
  };
  static const std::uint8_t kX64Code[] = {
      0xb8, 0x2a, 0x00, 0x00, 0x00, // mov eax, 42
      0xc3,                        // ret
  };

  const std::uint8_t* code = nullptr;
  std::size_t code_size = 0;

#if defined(__aarch64__) || defined(_M_ARM64)
  code = kArm64Code;
  code_size = sizeof(kArm64Code);
#elif defined(__x86_64__) || defined(_M_X64)
  code = kX64Code;
  code_size = sizeof(kX64Code);
#else
  SKIP("no code sequence for this architecture");
#endif

  {
    JitWriteScope scope;
    std::memcpy(arena->base(), code, code_size);
  }
  FlushInstructionCache(arena->base(), code_size);
  CHECK(arena->Protect(0, page, MemoryAccess::ReadExecute));

  using Function = int (*)();
  auto function = reinterpret_cast<Function>(arena->base());
  CHECK(function() == 42);
}

void TestWaitWake() {
  using namespace wincompat::host;

  std::atomic<std::uint32_t> word{0};
  std::atomic<bool> started{false};

  std::thread waiter([&] {
    started.store(true);
    while (word.load(std::memory_order_acquire) == 0) {
      WaitAddress::Wait(word, 0);
    }
  });

  while (!started.load()) {
    std::this_thread::yield();
  }
  std::this_thread::sleep_for(std::chrono::milliseconds(10));
  word.store(1, std::memory_order_release);
  WaitAddress::WakeAll(word);
  waiter.join();

  CHECK(word.load() == 1);
}

void TestWaitFor() {
  using namespace wincompat::host;

  std::atomic<std::uint32_t> word{0};
  const auto start = std::chrono::steady_clock::now();
  const bool timed_out =
      WaitAddress::WaitFor(word, 0, std::chrono::milliseconds(50));
  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                           std::chrono::steady_clock::now() - start)
                           .count();
  CHECK(!timed_out);
  CHECK(elapsed >= 40);
  CHECK(elapsed < 5000);

  std::thread waker([&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    word.store(7, std::memory_order_release);
    WaitAddress::WakeAll(word);
  });
  const bool woke = WaitAddress::WaitFor(word, 0, std::chrono::seconds(5));
  waker.join();
  CHECK(woke);
  CHECK(word.load() == 7);
}

void TestMetrics() {
  using namespace wincompat::host;

  Metrics& metrics = Metrics::Instance();
  metrics.Reset();
  metrics.AddJitBytes(1234);
  metrics.RecordJitCacheHit();
  metrics.RecordJitCacheMiss();
  metrics.AddShaderCompileTime(99);
  metrics.RecordGraphicsAllocation(4096);
  metrics.RecordFrame(16666666);

  std::atomic<std::uint64_t> timer_counter{0};
  {
    ScopedTimer timer{timer_counter};
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  CHECK(timer_counter.load() >= 500000);

  const MetricsSnapshot snapshot = metrics.Snapshot();
  CHECK(snapshot.jit_bytes_allocated == 1234);
  CHECK(snapshot.jit_cache_hits == 1);
  CHECK(snapshot.jit_cache_misses == 1);
  CHECK(snapshot.shader_compile_ns == 99);
  CHECK(snapshot.graphics_allocations == 1);
  CHECK(snapshot.graphics_bytes_allocated == 4096);
  CHECK(snapshot.frames == 1);
  CHECK(snapshot.frame_ns == 16666666);

  const std::string json = metrics.ToJson();
  CHECK(json.find("\"jit\"") != std::string::npos);
  CHECK(json.find("\"resident_bytes\"") != std::string::npos);
}

const TestCase kTests[] = {
    {"platform stats", TestPlatformStats},
    {"virtual arena", TestVirtualArena},
    {"JIT code emission and execution", TestJitExecution},
    {"wait/wake", TestWaitWake},
    {"wait with timeout", TestWaitFor},
    {"metrics", TestMetrics},
};

void Run(const TestCase& test) {
  try {
    test.fn();
    std::printf("[PASS] %s\n", test.name);
  } catch (const SkipTest& skip) {
    ++g_skips;
    std::printf("[SKIP] %s: %s\n", test.name, skip.reason.c_str());
  } catch (const std::exception& error) {
    ++g_failures;
    std::printf("[FAIL] %s: %s\n", test.name, error.what());
  } catch (...) {
    ++g_failures;
    std::printf("[FAIL] %s: unknown exception\n", test.name);
  }
}

} // namespace

int main() {
  for (const TestCase& test : kTests) {
    Run(test);
  }

  const int passed =
      static_cast<int>(sizeof(kTests) / sizeof(kTests[0])) - g_failures -
      g_skips;
  std::printf("\n%d passed, %d skipped, %d failed\n", passed, g_skips,
              g_failures);
  return g_failures == 0 ? 0 : 1;
}
