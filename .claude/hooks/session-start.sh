#!/bin/bash
# Bootstrap remote Claude Code sessions. Local setup is documented in INSTALL.md.
set -euo pipefail

if [ "${CLAUDE_CODE_REMOTE:-}" = "true" ]; then
  exec bash "$(dirname -- "${BASH_SOURCE[0]}")/../../scripts/setup-dev.sh"
fi
