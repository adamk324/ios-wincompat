// SPDX-License-Identifier: MIT
#include "wincompat/host/Platform.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <psapi.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#include <mach/task_info.h>
#include <sys/resource.h>
#include <unistd.h>
#else
#include <sys/resource.h>
#include <unistd.h>

#include <cstdio>
#include <fstream>
#include <string>
#endif

namespace wincompat::host {
namespace {

#if defined(_WIN32)
std::uint64_t FileTimeToNanoseconds(const FILETIME& value) noexcept {
  ULARGE_INTEGER ticks{};
  ticks.LowPart = value.dwLowDateTime;
  ticks.HighPart = value.dwHighDateTime;
  return static_cast<std::uint64_t>(ticks.QuadPart) * 100ull;
}
#elif !defined(__APPLE__)
std::uint64_t TimeValToNanoseconds(const timeval& value) noexcept {
  return static_cast<std::uint64_t>(value.tv_sec) * 1000000000ull +
         static_cast<std::uint64_t>(value.tv_usec) * 1000ull;
}
#endif

} // namespace

std::size_t PageSize() noexcept {
#if defined(_WIN32)
  SYSTEM_INFO info{};
  ::GetSystemInfo(&info);
  return static_cast<std::size_t>(info.dwPageSize);
#else
  const long result = ::sysconf(_SC_PAGESIZE);
  return result > 0 ? static_cast<std::size_t>(result) : 4096;
#endif
}

MemoryStats QueryMemoryStats() noexcept {
#if defined(_WIN32)
  PROCESS_MEMORY_COUNTERS_EX counters{};
  if (::GetProcessMemoryInfo(
          ::GetCurrentProcess(),
          reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
          sizeof(counters))) {
    return {static_cast<std::uint64_t>(counters.WorkingSetSize),
            static_cast<std::uint64_t>(counters.PeakWorkingSetSize)};
  }
  return {};
#elif defined(__APPLE__)
  mach_task_basic_info_data_t info{};
  mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
  if (::task_info(::mach_task_self(), MACH_TASK_BASIC_INFO,
                  reinterpret_cast<task_info_t>(&info), &count) ==
      KERN_SUCCESS) {
    return {static_cast<std::uint64_t>(info.resident_size),
            static_cast<std::uint64_t>(info.resident_size_max)};
  }
  return {};
#else
  std::uint64_t resident = 0;
  std::uint64_t peak = 0;

  if (std::ifstream statm{"/proc/self/statm"}) {
    long total_pages = 0;
    long resident_pages = 0;
    if (statm >> total_pages >> resident_pages) {
      resident = static_cast<std::uint64_t>(resident_pages) * PageSize();
    }
  }

  if (std::ifstream status{"/proc/self/status"}) {
    std::string line;
    while (std::getline(status, line)) {
      if (line.rfind("VmHWM:", 0) == 0) {
        unsigned long long kilobytes = 0;
        if (std::sscanf(line.c_str() + 6, "%llu", &kilobytes) == 1) {
          peak = static_cast<std::uint64_t>(kilobytes) * 1024ull;
        }
        break;
      }
    }
  }

  if (peak == 0) {
    peak = resident;
  }
  return {resident, peak};
#endif
}

CpuTime QueryProcessCpuTime() noexcept {
#if defined(_WIN32)
  FILETIME creation{};
  FILETIME exit{};
  FILETIME kernel{};
  FILETIME user{};
  if (::GetProcessTimes(::GetCurrentProcess(), &creation, &exit, &kernel,
                        &user)) {
    return {FileTimeToNanoseconds(user), FileTimeToNanoseconds(kernel)};
  }
  return {};
#else
  rusage usage{};
  if (::getrusage(RUSAGE_SELF, &usage) != 0) {
    return {};
  }
#if defined(__APPLE__)
  auto to_ns = [](const timeval& value) {
    return static_cast<std::uint64_t>(value.tv_sec) * 1000000000ull +
           static_cast<std::uint64_t>(value.tv_usec) * 1000ull;
  };
  return {to_ns(usage.ru_utime), to_ns(usage.ru_stime)};
#else
  return {TimeValToNanoseconds(usage.ru_utime),
          TimeValToNanoseconds(usage.ru_stime)};
#endif
#endif
}

} // namespace wincompat::host
