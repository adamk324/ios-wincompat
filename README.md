# iOS Windows Compatibility Runtime ("WinCompat")

An independent, from-upstream Windows compatibility runtime for Apple Silicon iOS
devices. The runtime combines:

- **Wine** for Win32/Win64 API compatibility,
- **FEX-Emu** for x86/x86-64 guest code translation to ARM64,
- **DXMT** for Direct3D 10/11 on Metal,
- **MoltenVK** for Vulkan on Metal.

This project is not a fork of, and does not use, any existing iOS compatibility
project. It is assembled from the upstream open-source components above with
original integration code.

## Status

| Phase | State |
| --- | --- |
| Phase 1 - technical feasibility | Complete (desktop research/build infrastructure) |
| Phase 2 - build infrastructure | In progress (M1 host services + iOS build validated in CI) |
| Phase 3 - CPU runtime | In progress (FEXCore builds for macOS and iOS arm64; guest x86-64 code executes under VIXL simulation on Darwin) |
| Phase 4 - Windows compatibility | Not started |
| Phase 5 - graphics | Not started |
| Phase 6 - optimization | Not started |

Nothing in this repository has been validated on a physical iPhone. CI builds and
simulator runs are not substitutes for device validation. What CI has and has not
proven is recorded in [docs/09-validation-log.md](docs/09-validation-log.md).

## Test build

An unsigned arm64 IPA that runs the FEX guest test on-device is published at
[v0.1.0-fex-test](https://github.com/adamk324/ios-wincompat/releases/tag/v0.1.0-fex-test).
It requires JIT to be enabled and your own signing/installation path; see
[docs/11-installation.md](docs/11-installation.md).

## Read the design first

- [Feasibility report](docs/01-feasibility.md)
- [Architecture](docs/02-architecture.md)
- [Dependency and compatibility matrix](docs/03-dependency-matrix.md)
- [FEX to Darwin integration](docs/04-fex-darwin-integration.md)
- [Graphics plan](docs/05-graphics-plan.md)
- [Performance and memory strategy](docs/06-performance-plan.md)
- [Roadmap](docs/07-roadmap.md)
- [Upstream audit evidence](docs/08-upstream-audit.md)
- [Validation log](docs/09-validation-log.md)
- [JIT provisioning on iOS](docs/10-jit-provisioning.md)
- [Installing the iOS test application](docs/11-installation.md)

## Repository layout

```
core/        Original host-services library (memory, JIT write scope, waits, metrics)
app/ios/     Minimal UIKit host application used to validate iOS builds
fex/         FEX integration tests (upstream FEX fetched separately, not vendored)
tests/       Host unit tests for core/
docs/        Phase 1 deliverables
.github/     GitHub Actions CI
```

## Building

Host tests (macOS/Windows/Linux):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo -DWINCOMPAT_BUILD_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Unsigned iOS device build (macOS with Xcode):

```sh
cmake -S . -B build-ios -G Xcode \
  -DCMAKE_SYSTEM_NAME=iOS \
  -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=17.0 \
  -DWINCOMPAT_BUILD_IOS_APP=ON \
  -DWINCOMPAT_BUILD_TESTS=OFF \
  -DCMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED=NO
cmake --build build-ios --config Release --target WinCompatApp
```

The unsigned `.app` produced by CI is a build artifact only. Installing it on a
device requires the user's own signing identity and provisioning profile; JIT
execution additionally requires an authorized JIT path (see
[docs/10-jit-provisioning.md](docs/10-jit-provisioning.md)).

FEXCore is fetched and patched with `bash scripts/fetch-fex.sh`. The exact
macOS and iOS configure commands are in `.github/workflows/ci.yml` and are
explained in [docs/04-fex-darwin-integration.md](docs/04-fex-darwin-integration.md).

## Licensing

Original code in this repository is MIT licensed (see `LICENSE`). Upstream
components keep their own licenses and are not vendored here yet; see
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
