#!/bin/bash
# Bootstrap a fresh Debian/Ubuntu development checkout.
set -euo pipefail

# Run from the repository root even when invoked via an absolute path.
cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."

# Ensure the upstream remote exists so `git fetch upstream` works for syncing
# updates from rh-hideout/pokeemerald-expansion. The container is ephemeral, so
# this is re-added every session. Idempotent: ignore the error if it exists.
git remote add upstream https://github.com/rh-hideout/pokeemerald-expansion.git 2>/dev/null || true

# Define the "ours" merge driver referenced by .gitattributes (e.g. README.md
# merge=ours), so `git merge upstream/master` keeps our version of those files
# verbatim instead of merging upstream's. This is per-clone local config, so it
# must be re-set each ephemeral session. Idempotent.
git config merge.ours.driver true || true

# Idempotent: skip the install if the cross-compiler is already present.
if command -v arm-none-eabi-gcc >/dev/null 2>&1; then
  echo "GBA toolchain already installed; skipping."
  exit 0
fi

echo "Installing GBA cross-compiler toolchain..."

packages=(binutils-arm-none-eabi gcc-arm-none-eabi libnewlib-arm-none-eabi libpng-dev python3)
apt=(apt-get)
if (( EUID != 0 )); then
  apt=(sudo apt-get)
fi

# Install directly first: these packages live in the base Ubuntu repos, whose
# index is already present in the container. We skip `apt-get update` in the
# common case because unrelated third-party PPAs (e.g. deadsnakes, ondrej/php)
# can 403 on update, which would otherwise abort this hook under `set -e` and
# waste startup time on retries. Only if the direct install fails do we fall
# back to an update (kept non-fatal with `|| true`) and retry.
if ! "${apt[@]}" install -y --no-install-recommends "${packages[@]}"; then
  "${apt[@]}" update -y || true
  "${apt[@]}" install -y --no-install-recommends "${packages[@]}"
fi

echo "GBA toolchain install complete."
