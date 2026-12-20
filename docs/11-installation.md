# Installing the iOS Test Application

## What you get

- Artifact: `WinCompatApp-unsigned-fex-arm64.ipa`
- Built by CI run `50566529062` from commit `c3f9e26`
- Unsigned, arm64, deployment target iOS 17.0
- Verified contents: a 3,353,648-byte ARM64 Mach-O executable containing
  FEXCore and the on-device guest test. It is **not** signed for any device.

It cannot be installed on a stock iPhone by double-clicking. It must be signed,
or hosted by a container app that is itself signed.

## Requirements

- iPhone or iPad, iOS 17.4 or newer for the StikDebug route (the project owner
  reports iOS 27.2.1 works).
- A JIT-enabling setup. The currently documented development route is
  StikDebug, optionally with LiveContainer (see
  [10-jit-provisioning.md](10-jit-provisioning.md)).
- Your own signing identity if you install it directly.

No certificates, provisioning profiles, or pairing files are stored in this
repository.

## Option A - LiveContainer + StikDebug

1. Download the IPA (release asset or Actions artifact).
2. Import the IPA into LiveContainer.
3. Use StikDebug to enable JIT for the container/app that will run WinCompat.
4. Launch WinCompat.
5. The diagnostics screen should report:
   - `MAP_JIT: available`
   - `JIT self-test: PASS (executed emitted code)`
   - `FEX guest test: PASS: native ARM64 FEX executed x86-64 guest (RAX=42, RBX=6)`
   - a Metal device name.

LiveContainer's JIT flow changes between versions; what matters is that the
process running WinCompat has JIT enabled before FEX allocates code memory.

## Option B - sign it yourself

Use your own signing tool and a development profile that includes
`get-task-allow`, install the app, then enable JIT with StikDebug before
launching it. GitHub Actions signing will be added only when user-provided
credentials are configured as repository secrets.

## What the app tests

- Host services: page size, resident/peak memory, `MAP_JIT` probe, and native
  execution of emitted ARM64 code.
- FEXCore: translates a small x86-64 guest (`7 * 6`, then `syscall`) to ARM64,
  executes it natively, and checks `RAX = 42`, `RBX = 6`.
- Metal: device name and unified-memory capability.

Not yet tested: Wine, DXMT, MoltenVK, or any real Windows application.

## Troubleshooting

| Symptom | Meaning |
| --- | --- |
| `MAP_JIT: UNAVAILABLE` | JIT was not enabled for the process. Enable it with StikDebug and relaunch. |
| `JIT is not enabled for this process` | Same as above. The runtime deliberately does not fall back to unprotected RWX memory. |
| `FEXCore is not linked in this build` | You are running the non-FEX artifact. Use the `-fex-` IPA. |
| Crash at launch | Capture the iOS crash report and the StikDebug log. |

## Safety

This is an unsigned development build. Do not run untrusted Windows binaries
with it.
