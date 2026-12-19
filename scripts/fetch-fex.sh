#!/usr/bin/env bash
# Fetch the pinned FEX revision and apply the documented Darwin FEXCore patch.
set -euo pipefail

FEX_COMMIT="9e48af430ede0a47ed31fad0d76e1aebe8e1549e"
FEX_URL="https://github.com/FEX-Emu/FEX.git"

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEST="${FEX_SOURCE_DIR:-${REPO_ROOT}/fex-src}"
PATCH="${REPO_ROOT}/patches/fex/0001-darwin-fexcore.patch"

if [ ! -d "${DEST}/.git" ]; then
  git init "${DEST}"
  git -C "${DEST}" remote add origin "${FEX_URL}"
fi

if ! git -C "${DEST}" cat-file -e "${FEX_COMMIT}^{commit}" 2>/dev/null; then
  git -C "${DEST}" fetch --depth 1 origin "${FEX_COMMIT}"
fi

git -C "${DEST}" checkout --detach "${FEX_COMMIT}"

# Submodules required by a FEXCore-only build. Tests, the VIXL simulator,
# Tracy, Zydis and the allocator are intentionally disabled in CI.
SUBMODULES=(
  External/fmt
  External/xxhash
  External/unordered_dense
  External/range-v3
  External/vixl
  External/Catch2
)
if ! git -C "${DEST}" submodule update --init --depth 1 "${SUBMODULES[@]}"; then
  echo "Shallow submodule fetch failed; retrying without --depth" >&2
  git -C "${DEST}" submodule update --init "${SUBMODULES[@]}"
fi

apply_patch() {
  local repo="$1"
  local patch="$2"
  if git -C "${repo}" apply --check "${patch}" 2>/dev/null; then
    git -C "${repo}" apply "${patch}"
    echo "Applied $(basename "${patch}")"
  elif git -C "${repo}" apply --reverse --check "${patch}" 2>/dev/null; then
    echo "$(basename "${patch}") already applied"
  else
    echo "error: ${patch} does not apply cleanly" >&2
    exit 1
  fi
}

apply_patch "${DEST}" "${PATCH}"
apply_patch "${DEST}/External/vixl" "${REPO_ROOT}/patches/vixl/0001-libcxx-transitive-includes.patch"
