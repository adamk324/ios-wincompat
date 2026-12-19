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
