// SPDX-License-Identifier: MIT
//
// Minimal FEXCore guest-execution smoke test.
//
// The guest is x86-64 machine code. FEX translates it to ARM64, and VIXL's
// ARM64 simulator executes that code on an x86_64 CI host. The guest ends with
// a SYSCALL; the test syscall handler captures RAX and longjmps back to main.
//
// This is a test harness, not a production syscall implementation.

#include <FEXCore/Config/Config.h>
#include <FEXCore/Core/Context.h>
#include <FEXCore/Core/CoreState.h>
#include <FEXCore/Core/HostFeatures.h>
#include <FEXCore/Core/SignalDelegator.h>
#include <FEXCore/Core/X86Enums.h>
#include <FEXCore/HLE/SyscallHandler.h>
#include <FEXCore/Utils/AllocatorHooks.h>

#include <csetjmp>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>

namespace {

std::jmp_buf g_exit_jump;
std::uint64_t g_guest_rax{};
std::uint64_t g_guest_rbx{};
int g_syscall_count{};

class TestSyscallHandler final : public FEXCore::HLE::SyscallHandler {
public:
  TestSyscallHandler(std::uint64_t begin, std::uint64_t end)
      : begin_{begin}, end_{end} {}

  void HandleSyscall(FEXCore::Core::CpuStateFrame* frame) override {
    ++g_syscall_count;
    g_guest_rax = frame->State.gregs[FEXCore::X86State::REG_RAX];
    g_guest_rbx = frame->State.gregs[FEXCore::X86State::REG_RBX];
    // Note: x86-64 SYSCALL clobbers RCX (return RIP) and R11 (RFLAGS), so the
    // test preserves the value it wants to inspect in RBX.
    std::longjmp(g_exit_jump, 1);
  }

  std::optional<FEXCore::ExecutableFileSectionInfo>
  LookupExecutableFileSection(FEXCore::Core::InternalThreadState*,
                              std::uint64_t) override {
    return std::nullopt;
  }

  FEXCore::HLE::ExecutableRangeInfo
  QueryGuestExecutableRange(FEXCore::Core::InternalThreadState*,
                            std::uint64_t address) override {
    if (address >= begin_ && address < end_) {
      return {begin_, end_ - begin_, true};
    }
    return {0, 0, false};
  }

private:
  std::uint64_t begin_{};
  std::uint64_t end_{};
};

class TestSignalDelegator final : public FEXCore::SignalDelegator {};

FEXCore::HostFeatures MakeHostFeatures() {
  FEXCore::HostFeatures features{};
  // Simulator-only configuration: FEXCore's host-type distinction is about
  // codegen conventions (Linux vs WoW64/ARM64EC), not the kernel underneath.
  features.ProcessFeatures.HostType =
      FEXCore::HostFeatures::HostTypeEnum::Linux;
  features.ProcessFeatures.Is64BitMode = true;
  features.ProcessFeatures.SupportsSVE128 = false;
  features.ProcessFeatures.SupportsSVE256 = false;
  features.SupportsAtomics = false;
  features.SupportsAVXInst = false;
  features.SupportsRAND = false;
  features.SupportsTSOImm9 = false;
  features.SupportsPreserveAllABI = false;
  features.SupportsMOPS = false;
  features.SupportsCPUIndexInTPIDRRO = false;
  features.SupportsCacheMaintenanceOps = true;
  features.SupportsCRC = true;
  features.DCacheLineLog2 = 6;
  features.ProcessPID = static_cast<std::uint32_t>(::getpid());
  features.CPUMIDRs.push_back(0x410FD034); // Cortex-A53-class MIDR
  return features;
}

} // namespace

#define STAGE(name)                                                            \
  do {                                                                         \
    std::fprintf(stderr, "[stage] %s\n", name);                                 \
    std::fflush(stderr);                                                       \
  } while (false)

int main() {
  STAGE("start");
  const std::size_t page = static_cast<std::size_t>(::sysconf(_SC_PAGESIZE));
  const std::size_t guest_size = page * 2;

  void* guest = ::mmap(nullptr, guest_size, PROT_READ | PROT_WRITE | PROT_EXEC,
                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (guest == MAP_FAILED) {
    std::perror("mmap");
    return 1;
  }

  // mov rax, 7; mov rcx, 6; imul rax, rcx; mov rbx, rcx; syscall
  static const std::uint8_t kGuestCode[] = {
      0x48, 0xC7, 0xC0, 0x07, 0x00, 0x00, 0x00, // mov rax, 7
      0x48, 0xC7, 0xC1, 0x06, 0x00, 0x00, 0x00, // mov rcx, 6
      0x48, 0x0F, 0xAF, 0xC1,                   // imul rax, rcx
      0x48, 0x89, 0xCB,                         // mov rbx, rcx
      0x0F, 0x05,                               // syscall
  };
  std::memcpy(guest, kGuestCode, sizeof(kGuestCode));

  const auto guest_begin = reinterpret_cast<std::uint64_t>(guest);
  const auto guest_end = guest_begin + guest_size;
  STAGE("guest memory ready");

  FEXCore::Config::Initialize();
  FEXCore::Config::Set(FEXCore::Config::CONFIG_IS64BIT_MODE, "1");
  FEXCore::Config::Set(
      FEXCore::Config::CONFIG_DISABLE_VIXL_INDIRECT_RUNTIME_CALLS, "0");
  FEXCore::Config::Set(FEXCore::Config::CONFIG_MULTIBLOCK, "0");
  FEXCore::Config::Set(FEXCore::Config::CONFIG_APP_FILENAME, "guest_smoke");
  FEXCore::Config::Set(FEXCore::Config::CONFIG_APP_CONFIG_NAME, "guest_smoke");

  STAGE("config ready");
  {
    void* probe = FEXCore::Allocator::aligned_alloc(4, 4);
    std::fprintf(stderr, "[stage] aligned_alloc(4, 4) = %p\n", probe);
    FEXCore::Allocator::aligned_free(probe);
  }
  TestSignalDelegator signal_delegator{};
  TestSyscallHandler syscall_handler{guest_begin, guest_end};

  auto context =
      FEXCore::Context::Context::CreateNewContext(MakeHostFeatures());
  STAGE("context created");
  context->SetSignalDelegator(&signal_delegator);
  context->SetSyscallHandler(&syscall_handler);

  if (!context->InitCore()) {
    std::printf("[FAIL] FEXCore InitCore failed\n");
    return 1;
  }
  STAGE("core initialized");

  FEXCore::Core::CPUState state{};

  // Minimal flat GDT: selector 0x08 is 64-bit code (L=1), 0x10 is data.
  static FEXCore::Core::CPUState::gdt_segment gdt[32]{};
  gdt[1].L = 1;
  gdt[1].P = 1;
  gdt[2].P = 1;
  state.segment_arrays[0] = gdt;
  state.cs_idx = 0x08;
  state.ss_idx = 0x10;
  state.ds_idx = 0x10;
  state.es_idx = 0x10;

  state.rip = guest_begin;
  state.gregs[FEXCore::X86State::REG_RSP] = guest_end - 16;
  state.flags[FEXCore::X86State::RFLAG_IF_LOC] = 1;

  STAGE("creating thread");
  auto* thread = context->CreateThread(&state);
  if (!thread) {
    std::printf("[FAIL] FEXCore CreateThread failed\n");
    return 1;
  }

  int failures = 0;
  STAGE("executing guest");
  if (setjmp(g_exit_jump) == 0) {
    context->ExecuteThread(thread);
    std::printf("[FAIL] guest returned without reaching the syscall\n");
    failures = 1;
  } else {
    // The longjmp leaves the simulator's C++ frames without unwinding. Leak
    // the context deliberately instead of running destructors on that state.
    context.release();

    if (g_syscall_count == 1) {
      std::printf("[PASS] guest reached syscall\n");
    } else {
      std::printf("[FAIL] syscall count %d\n", g_syscall_count);
      ++failures;
    }

    if (g_guest_rax == 42) {
      std::printf("[PASS] guest RAX = 42 (7 * 6)\n");
    } else {
      std::printf("[FAIL] guest RAX = %llu, expected 42\n",
                  static_cast<unsigned long long>(g_guest_rax));
      ++failures;
    }

    if (g_guest_rbx == 6) {
      std::printf("[PASS] guest RBX = 6\n");
    } else {
      std::printf("[FAIL] guest RBX = %llu, expected 6\n",
                  static_cast<unsigned long long>(g_guest_rbx));
      ++failures;
    }
  }

  ::munmap(guest, guest_size);
  return failures == 0 ? 0 : 1;
}
