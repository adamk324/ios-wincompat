// SPDX-License-Identifier: MIT
//
// Minimal, framework-free smoke test for FEX's ARM64 emitter on Darwin.
// It checks raw instruction encodings, so it does not depend on VIXL's
// disassembler or Catch2's test discovery.

#include <CodeEmitter/Emitter.h>

#include <cstdint>
#include <cstdio>

namespace {
int g_failures = 0;

void Expect(const char* name, std::uint32_t actual, std::uint32_t expected) {
  if (actual == expected) {
    std::printf("[PASS] %-22s 0x%08x\n", name, actual);
  } else {
    std::printf("[FAIL] %-22s got 0x%08x expected 0x%08x\n", name, actual,
                expected);
    ++g_failures;
  }
}
} // namespace

int main() {
  std::uint32_t buffer[64]{};
  ARMEmitter::Emitter emitter{reinterpret_cast<std::uint8_t*>(buffer),
                              sizeof(buffer)};

  using namespace ARMEmitter;

  emitter.add(Size::i64Bit, XReg::x0, XReg::x1, XReg::x2);
  emitter.sub(Size::i32Bit, WReg::w3, WReg::w4, WReg::w5);
  emitter.eor(Size::i64Bit, XReg::x6, XReg::x7, XReg::x8);
  emitter.mov(Size::i64Bit, XReg::x0, XReg::x1);
  emitter.ret();
  emitter.nop();

  Expect("add x0, x1, x2", buffer[0], 0x8B020020);
  Expect("sub w3, w4, w5", buffer[1], 0x4B050083);
  Expect("eor x6, x7, x8", buffer[2], 0xCA0800E6);
  Expect("mov x0, x1", buffer[3], 0xAA0103E0);
  Expect("ret", buffer[4], 0xD65F03C0);
  Expect("nop", buffer[5], 0xD503201F);

  std::printf("\n%d encoding checks failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}
