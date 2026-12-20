# Validation Log

This log records what was actually executed, where, and what it does not prove.
Simulator or host results are never presented as device validation.

## 2026-12-19 - Milestone M1 (host services, CI)

- Repository: https://github.com/adamk324/ios-wincompat
- Code commit validated: `45b0bb3`
- CI run: `50543526541` - success
- Dependency pin workflow: success (`deps/verify_manifest.py` against the
  GitHub API for all four upstream components)

| Job | Runner | Result |
| --- | --- | --- |
| Host tests (macOS) | `macos-15-intel` (x86_64) | 6 passed, 0 skipped, 0 failed |
| Host tests (Windows) | `windows-latest` (x64, MSVC) | 6 passed, 0 skipped, 0 failed |
| iOS arm64 device build | `macos-15-intel` + Xcode 16.4, iPhoneOS 18.5 SDK | Build succeeded |
| Dependency pins | `ubuntu-latest` | All pinned commits verified upstream |

Tests exercised: platform statistics, virtual arena reserve/commit/protect/
decommit, JIT code emission and execution, wait/wake, timed wait, metrics and
scoped timers.

### Artifact verification

- Artifact: `WinCompatApp-unsigned-arm64` (12,587 bytes compressed).
- Contents: `Info.plist`, `PkgInfo`, and `WinCompatApp`.
- `WinCompatApp` is 76,224 bytes, Mach-O magic `0xfeedfacf`, cputype
  `0x0100000c` (ARM64), filetype 2 (`MH_EXECUTE`), 24 load commands.
- It is unsigned and was not installed on a device.

### Limits of this validation

- **No physical iPhone was available.** Nothing in this log proves on-device
  behavior.
- **No JIT entitlement was validated.** The iOS app only probes `MAP_JIT` and
  reports failure with an errno when JIT is not enabled.
- **Owner-reported JIT path (not verified here):** StikDebug with LiveContainer
  enables JIT for sideloaded apps on iOS 27.2.1 (reported 2026-12-19). No
  physical device was available to independently confirm it. See
  [10-jit-provisioning.md](10-jit-provisioning.md).
- **ARM64 JIT code was compiled but not executed.** GitHub's ARM64 macOS
  runners are not available to this account, so host tests ran on x86_64
  macOS and Windows. The JIT test executed x86-64 code there. The iOS build
  compiled the ARM64 path.
- **No FEX, Wine, DXMT, or MoltenVK integration exists yet**, so no Windows
  application or graphics workload was run.
- The iOS build is a compile/link/package check, not a runtime check.

## 2026-12-19 - FEXCore Darwin build (Phase 3 groundwork)

- Code commit validated: `1199631`
- CI run: `50550300333` - success
- FEX pin: `9e48af430ede0a47ed31fad0d76e1aebe8e1549e`
- Darwin patch: `patches/fex/0001-darwin-fexcore.patch` (17 files, 320
  insertions, 13 deletions)
- Fetch/build script: `scripts/fetch-fex.sh`

| Build | Generator | Result |
| --- | --- | --- |
| FEXCore, macOS x86_64 host | Unix Makefiles | `libFEXCore.a`, `lipo -info` reports x86_64 |
| FEXCore, iOS arm64 device | Unix Makefiles + iOS toolchain | `libFEXCore.a`, `lipo -info` reports arm64 |

Artifact: `FEXCore-darwin-libraries` (22,620,696 bytes), containing
`libFEXCore-macos-x86_64.a` and `libFEXCore-ios-arm64.a`.

### Limits

- This proves FEXCore **compiles and archives** for Darwin and iOS. It does not
  prove that translated guest code executes correctly.
- The VIXL ARM64 simulator test suite was not built in this milestone, and no
  Emitter/API tests were run.
- The library is not yet linked into the iOS host app or into Wine.
- No physical iPhone validation.
- The macOS host library is x86_64; FEX's ARM64 host code paths were compiled
  only by the iOS build, not executed.

## 2026-12-20 - FEX ARM64 emitter smoke test

- Code commit validated: `0aa174a`
- CI run: `50557465222` - success
- Test: `fex/tests/emitter_smoke.cpp`, an owned, framework-free test that
  emits ARM64 instructions with FEX's emitter and compares raw encodings.
- Result: 6/6 encoding checks passed on macOS x86_64:
  `add`, `sub`, `eor`, `mov`, `ret`, `nop`.

### Blocked upstream test suite

FEX's own Catch2 emitter tests build on Darwin but crash with SIGSEGV inside
VIXL's disassembler under Darwin's libc++ (`memmove` to a null destination).
LLDB confirmed the crash, but the one-frame trace did not identify the caller.
The crashing suite is parked; the owned encoding test above covers the emitter
itself. The VIXL `<map>` include patch is retained under `patches/vixl/` for
when the suite is revisited.

### Limits

- The smoke test checks instruction encodings only. It does not execute
  generated ARM64 code.
- No device validation.

## 2026-12-20 - First translated guest execution (Phase 3)

- Code commit validated: `110db57`
- CI run: `50565133569` - success
- Guest x86-64 code:
  `mov rax, 7; mov rcx, 6; imul rax, rcx; mov rbx, rcx; syscall`
- FEXCore translated the guest to ARM64; the VIXL ARM64 simulator executed the
  translated code on the x86_64 macOS runner.
- The test syscall handler observed `RAX = 42` and `RBX = 6`, matching x86-64
  semantics. (`SYSCALL` itself clobbers RCX and R11, which the test accounts
  for.)
- Harness: `fex/tests/guest_smoke.cpp`, using a minimal FEXCore context, a test
  syscall handler, a flat 64-bit GDT, VIXL simulation, and a test-only longjmp
  to leave the simulator.

### Limits

- Simulator only, not an iPhone.
- One basic block of integer ALU instructions; no guest memory loads/stores,
  branches between translated blocks, exceptions, or threads.
- The harness uses FEX's Linux host-type codegen conventions because it is a
  simulator test; it is not the Wine/Darwin host integration.
- Wine is not involved yet.

## 2026-12-20 - FEX linked into the iOS host app

- Code commit validated: `c3f9e26`
- CI run: `50566529062` - success
- Artifact: `WinCompatApp-unsigned-fex-ipa`
  (`WinCompatApp-unsigned-fex-arm64.ipa`, 572,659 bytes).
- Verified locally: the IPA contains a 3,353,648-byte ARM64 Mach-O executable,
  and the binary contains FEXCore symbols and the on-device guest-test code.

### Limits

- The IPA is **unsigned**; it was not installed on a device.
- The on-device JIT path was not executed. JIT availability depends on the
  StikDebug/LiveContainer setup (owner-reported on iOS 27.2.1).
- The app runs a raw FEX guest test, not Wine or a Windows application.
- This is a build/package verification, not device validation.
