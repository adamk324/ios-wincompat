// SPDX-License-Identifier: MIT
//
// On-device FEXCore guest test for the iOS host application.
// This is a raw FEX harness: it is not yet running inside Wine.

#include "GuestTest.h"

#include <csetjmp>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>
#include <unistd.h>

#include "wincompat/host/Platform.h"
#include "wincompat/host/VirtualMemory.h"

#ifdef WINCOMPAT_HAVE_FEX
#include <FEXCore/Config/Config.h>
#include <FEXCore/Core/Context.h>
#include <FEXCore/Core/CoreState.h>
#include <FEXCore/Core/HostFeatures.h>
#include <FEXCore/Core/SignalDelegator.h>
#include <FEXCore/Core/X86Enums.h>
#include <FEXCore/HLE/SyscallHandler.h>
#include <FEXCore/Utils/AllocatorHooks.h>
#endif

namespace wincompat::app {
namespace {

#ifdef WINCOMPAT_HAVE_FEX

std::jmp_buf g_exit_jump;
std::uint64_t g_guest_rax{};
std::uint64_t g_guest_rbx{};
int g_syscall_count{};

class GuestSyscallHandler final : public FEXCore::HLE::SyscallHandler {
public:
  GuestSyscallHandler(std::uint64_t begin, std::uint64_t end)
      : begin_{begin}, end_{end} {}

  void HandleSyscall(FEXCore::Core::CpuStateFrame* frame) override {
    ++g_syscall_count;
    g_guest_rax = frame->State.gregs[FEXCore::X86State::REG_RAX];
    g_guest_rbx = frame->State.gregs[FEXCore::X86State::REG_RBX];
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

class GuestSignalDelegator final : public FEXCore::SignalDelegator {};

FEXCore::HostFeatures MakeHostFeatures() {
  FEXCore::HostFeatures features{};
  // Raw-FEX harness on Darwin. This is not the Wine host type; Wine
  // integration will select Wow64 when the syscall bridge exists.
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

std::string RunFexNative() {
  using namespace wincompat::host;

  const JitCapability capability = QueryJitCapability();
  if (!capability.map_jit_supported) {
    return "SKIPPED: JIT is not enabled for this process (MAP_JIT errno " +
           std::to_string(capability.last_error) +
           "). Enable JIT (for example with StikDebug/LiveContainer) and "
           "relaunch.";
  }

  const std::size_t page = PageSize();
  auto guest = VirtualArena::Reserve(page * 2);
  if (!guest) {
    return "FAILED: could not reserve guest memory";
  }
  if (!guest->Commit(0, page * 2, MemoryAccess::ReadWrite)) {
    return "FAILED: could not commit guest memory";
  }

  auto* base = static_cast<std::uint8_t*>(guest->base());
  const std::uint64_t begin = reinterpret_cast<std::uint64_t>(base);
  const std::uint64_t end = begin + page * 2;

  // mov rax, 7; mov rcx, 6; imul rax, rcx; mov rbx, rcx; syscall
  static const std::uint8_t kGuestCode[] = {
      0x48, 0xC7, 0xC0, 0x07, 0x00, 0x00, 0x00, // mov rax, 7
      0x48, 0xC7, 0xC1, 0x06, 0x00, 0x00, 0x00, // mov rcx, 6
      0x48, 0x0F, 0xAF, 0xC1,                   // imul rax, rcx
      0x48, 0x89, 0xCB,                         // mov rbx, rcx
      0x0F, 0x05,                               // syscall
  };
  std::memcpy(base, kGuestCode, sizeof(kGuestCode));

  FEXCore::Config::Initialize();
  FEXCore::Config::Set(FEXCore::Config::CONFIG_IS64BIT_MODE, "1");
  FEXCore::Config::Set(
      FEXCore::Config::CONFIG_DISABLE_VIXL_INDIRECT_RUNTIME_CALLS, "0");
  FEXCore::Config::Set(FEXCore::Config::CONFIG_MULTIBLOCK, "0");
  FEXCore::Config::Set(FEXCore::Config::CONFIG_APP_FILENAME,
                       "wincompat_guest_test");
  FEXCore::Config::Set(FEXCore::Config::CONFIG_APP_CONFIG_NAME,
                       "wincompat_guest_test");

  GuestSignalDelegator signal_delegator{};
  GuestSyscallHandler syscall_handler{begin, end};

  auto context =
      FEXCore::Context::Context::CreateNewContext(MakeHostFeatures());
  context->SetSignalDelegator(&signal_delegator);
  context->SetSyscallHandler(&syscall_handler);

  if (!context->InitCore()) {
    return "FAILED: FEXCore InitCore";
  }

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

  state.rip = begin;
  state.gregs[FEXCore::X86State::REG_RSP] = end - 16;
  state.flags[FEXCore::X86State::RFLAG_IF_LOC] = 1;

  auto* thread = context->CreateThread(&state);
  if (!thread) {
    return "FAILED: FEXCore CreateThread";
  }

  if (setjmp(g_exit_jump) == 0) {
    context->ExecuteThread(thread);
    return "FAILED: guest returned without reaching syscall";
  }

  // The longjmp skipped simulator/JIT frames; leak the context deliberately
  // instead of running destructors on inconsistent state.
  context.release();

  if (g_syscall_count != 1) {
    return "FAILED: syscall count " + std::to_string(g_syscall_count);
  }
  if (g_guest_rax != 42) {
    return "FAILED: guest RAX " + std::to_string(g_guest_rax) +
           ", expected 42";
  }
  if (g_guest_rbx != 6) {
    return "FAILED: guest RBX " + std::to_string(g_guest_rbx) +
           ", expected 6";
  }
  return "PASS: native ARM64 FEX executed x86-64 guest (RAX=42, RBX=6)";
}

#endif // WINCOMPAT_HAVE_FEX

} // namespace

std::string RunFexGuestTest() {
#ifdef WINCOMPAT_HAVE_FEX
  return RunFexNative();
#else
  return "SKIPPED: FEXCore is not linked in this build";
#endif
}

} // namespace wincompat::app
