// SPDX-License-Identifier: MIT
#import <Metal/Metal.h>
#import <UIKit/UIKit.h>

#include <cstring>
#include <sstream>
#include <string>

#include "GuestTest.h"
#include "wincompat/host/Platform.h"
#include "wincompat/host/VirtualMemory.h"

namespace {

std::string RunJitSelfTest() {
  using namespace wincompat::host;

  const JitCapability capability = QueryJitCapability();
  if (!capability.map_jit_supported) {
    return "JIT self-test: SKIPPED (MAP_JIT unavailable)";
  }

  auto arena = VirtualArena::Reserve(PageSize(), true);
  if (!arena) {
    return "JIT self-test: FAILED (could not reserve JIT memory)";
  }
  if (!arena->Commit(0, PageSize(), MemoryAccess::ReadWriteExecute)) {
    return "JIT self-test: FAILED (could not commit JIT memory)";
  }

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
  return "JIT self-test: SKIPPED (unsupported architecture)";
#endif

  {
    JitWriteScope scope;
    std::memcpy(arena->base(), code, code_size);
  }
  FlushInstructionCache(arena->base(), code_size);
  if (!arena->Protect(0, PageSize(), MemoryAccess::ReadExecute)) {
    return "JIT self-test: FAILED (could not make memory executable)";
  }

  using Function = int (*)();
  auto function = reinterpret_cast<Function>(arena->base());
  return function() == 42 ? "JIT self-test: PASS (executed emitted code)"
                          : "JIT self-test: FAILED (wrong result)";
}

std::string BuildDiagnostics() {
  using namespace wincompat::host;

  std::ostringstream out;
  out << "WinCompat host diagnostics\n\n";
  out << "page size: " << PageSize() << " bytes\n";

  const MemoryStats memory = QueryMemoryStats();
  out << "resident: " << memory.resident_bytes / (1024 * 1024) << " MiB\n";
  out << "peak resident: " << memory.peak_resident_bytes / (1024 * 1024)
      << " MiB\n";

  const JitCapability capability = QueryJitCapability();
  out << "MAP_JIT: " << (capability.map_jit_supported ? "available" : "UNAVAILABLE")
      << "\n";
  if (!capability.map_jit_supported) {
    out << "  errno: " << capability.last_error
        << " (a JIT entitlement is required on iOS)\n";
  }
  out << "JIT write-protect toggle: "
      << (capability.write_protect_toggle_supported ? "yes" : "no") << "\n";
  out << RunJitSelfTest() << "\n\n";

  id<MTLDevice> device = MTLCreateSystemDefaultDevice();
  out << "Metal device: " << (device ? [[device name] UTF8String] : "none")
      << "\n";
  out << "Metal unified memory: "
      << (device && [device hasUnifiedMemory] ? "yes" : "no") << "\n\n";

  out << "FEX guest test: " << wincompat::app::RunFexGuestTest() << "\n\n";
  out << "Wine, DXMT and MoltenVK are not integrated yet.\n";
  return out.str();
}

} // namespace

@interface AppDelegate : UIResponder <UIApplicationDelegate>
@property(strong, nonatomic) UIWindow* window;
@end

@implementation AppDelegate

- (BOOL)application:(UIApplication*)application
    didFinishLaunchingWithOptions:(NSDictionary*)launchOptions {
  (void)application;
  (void)launchOptions;

  self.window = [[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds];

  UIViewController* controller = [[UIViewController alloc] init];
  controller.view.backgroundColor = [UIColor systemBackgroundColor];

  UITextView* text =
      [[UITextView alloc] initWithFrame:controller.view.bounds];
  text.autoresizingMask =
      UIViewAutoresizingFlexibleWidth | UIViewAutoresizingFlexibleHeight;
  text.editable = NO;
  text.font = [UIFont monospacedSystemFontOfSize:13
                                        weight:UIFontWeightRegular];
  text.text = [NSString stringWithUTF8String:BuildDiagnostics().c_str()];
  [controller.view addSubview:text];

  self.window.rootViewController = controller;
  [self.window makeKeyAndVisible];
  return YES;
}

@end

int main(int argc, char* argv[]) {
  @autoreleasepool {
    return UIApplicationMain(argc, argv, nil,
                             NSStringFromClass([AppDelegate class]));
  }
}
