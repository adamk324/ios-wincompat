# JIT Provisioning on iOS

## Why this matters

FEX has no interpreter backend; it emits ARM64 code and executes it. iOS does
not allow writable-executable memory unless the process is authorized. JIT
provisioning is therefore a hard runtime dependency, not an optional
performance feature.

## Runtime behavior in this project

- At startup the runtime probes `MAP_JIT` by creating and releasing one page.
- If the probe fails, the app reports the exact `errno` and stops the emulation
  subsystem. It never falls back to unprotected RWX memory.
- If the probe succeeds, JIT memory is allocated with `MAP_JIT`.
- On iOS the SDK does not expose `pthread_jit_write_protect_np`; code writes to
  the entitled mapping directly and always invalidates the instruction cache
  before execution.
- On Apple Silicon macOS the write-protect toggle is used when available.

## Provisioning routes

| Route | Mechanism | App Store | Assessment |
| --- | --- | --- | --- |
| Apple-granted JIT entitlement | Provisioning profile / code-signing entitlement honored by the kernel | No | Authoritative, but not generally available to developers. |
| Debugger-based JIT enabler | App is signed with `get-task-allow`; an on-device debugger attaches and enables JIT | No | Practical for sideloaded development. Reported working by the project owner with StikDebug + LiveContainer on iOS 27.2.1. |
| Jailbreak / TrollStore-style install | Platform privilege grants entitlements | No | Not assumed by this project. |
| Interpreter CPU backend | No executable memory required | Maybe | Does not exist upstream in FEX. Implementing one is a large project with a large performance cost. |

## StikDebug + LiveContainer

Verified from the upstream repositories on 2026-12-19:

- **StikDebug** - https://github.com/StikDebug/StikDebug
  - Commit `a70698fb4d720c8dfcbe98b444e28ebfb8fe2b36`, AGPL-3.0.
  - "An on-device debugger/JIT enabler for iOS versions 17.4+, powered by
    idevice."
  - Enables JIT for sideloaded apps that have the `get-task-allow`
    entitlement.
  - Requires a device pairing file and a loopback VPN profile (Upstream README
    documents Clash Mi plus `loopback.yaml`).
  - Upstream compatibility table: iOS 17.4-18.x fully supported; iOS 26+
    supported with limited app availability and scripts.
- **LiveContainer** - https://github.com/LiveContainer/LiveContainer
  - Commit `8db91242de6e8aba139bbb97dcd897dc7ea6294b`, AGPL-3.0.
  - Runs iOS apps without installing them, which lets a development build be
    hosted inside one signed container.

Owner report (2026-12-19): JIT works through StikDebug with LiveContainer on
iOS 27.2.1. This has **not** been independently validated by this project
because no physical iPhone is available in the current environment. CI cannot
validate it.

## Licensing boundary

StikDebug and LiveContainer are separate development tools under AGPL-3.0.
Using them as separate apps does not change this repository's licensing.
Linking an AGPL component such as the StikJIT framework into our app would
create AGPL obligations for the combined work; that is not done here.

## Device validation procedure

1. Build the unsigned app (CI artifact) or a development-signed build.
2. Sign with a development profile that includes `get-task-allow`.
3. Install directly or host the app in LiveContainer.
4. Launch StikDebug and enable JIT for the app.
5. Launch WinCompat and read the diagnostics screen:
   - `MAP_JIT: available`
   - `JIT self-test: PASS (executed emitted code)`
6. Record the device model, iOS version, StikDebug version, LiveContainer
   version, and the diagnostic output.
7. If `MAP_JIT` fails, capture the `errno` and the StikDebug log before
   concluding anything.

## Security notes

- Debugger-based JIT requires the app to be debuggable
  (`get-task-allow`); do not use such builds for untrusted guest code.
- Never commit pairing files, certificates, or provisioning profiles.
- This route is for development and research, not for production or App Store
  distribution.
