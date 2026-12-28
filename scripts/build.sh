#!/usr/bin/env bash
# Build everything that ./hexkey needs: the C++ programs and the web app.
#
#   scripts/build.sh          both
#   scripts/build.sh core     only the C++ programs, enough for "./hexkey manual"
#
# HEXKEY_JOBS sets the number of compilers that run at once (default 2).
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

case "${1:-all}" in
  all) need_node ;;
  core) ;;
  *) echo "usage: scripts/build.sh [core]" >&2; exit 2 ;;
esac

build_core build
if [[ "${1:-all}" == all ]]; then
  install_web_packages
  npm --prefix web run --silent build
  echo "Ready. Start with: ./hexkey serve"
fi
