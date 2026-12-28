#!/usr/bin/env bash
# Run every check. Two independent halves run at the same time; each writes its own log.
#
#   scripts/check.sh           everything
#   scripts/check.sh --fast    without the sanitizers and without the browser
#
# HEXKEY_BROWSER  a Chrome or Chromium to use instead of the one that Playwright installs
# HEXKEY_JOBS     compilers that each half may run at once (default 2)
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/common.sh"

fast=no
case "${1:-}" in
  "") ;;
  --fast) fast=yes ;;
  *) echo "usage: scripts/check.sh [--fast]" >&2; exit 2 ;;
esac
[[ -x "$python" ]] || { echo "Run scripts/install-tools.sh first." >&2; exit 2; }
need_node

export NO_COLOR=1
logs="$(mktemp -d)"
server_pid=""
cleanup() {
  [[ -z "$server_pid" ]] || kill "$server_pid" 2>/dev/null || true
  rm -rf "$logs"
}
trap cleanup EXIT

core() {
  git ls-files -z --cached --others --exclude-standard '*.cpp' '*.hpp' |
    xargs -0 "$root/.tools/venv/bin/clang-format" --dry-run -Werror
  "$python" -m ruff check .
  "$python" -m ruff format --check .
  build_core build
  ./build/hexkey-tests
  "$python" -m pytest tests/py
}

web() {
  install_web_packages
  npm --prefix web run --silent check
  npm --prefix web run --silent test
  npm --prefix web run --silent build
}

sanitizers() {
  build_core build/sanitize -DHEXKEY_SANITIZE=ON -DCMAKE_BUILD_TYPE=Debug \
    -DCMAKE_CXX_FLAGS_DEBUG="-O1 -g -D_GLIBCXX_ASSERTIONS"
  # The same tests. The random designs are fewer, because every step is ten times slower.
  ./build/sanitize/hexkey-tests --rounds 60
}

browser() {
  "$python" -m server serve --port 0 --no-browser >"$logs/server" &
  server_pid=$!
  for _ in $(seq 50); do
    HEXKEY_URL="$(grep -o 'http://[^ ]*' "$logs/server" || true)"
    [[ -n "$HEXKEY_URL" ]] && break
    sleep 0.1
  done
  export HEXKEY_URL
  local status=0
  npm --prefix web run --silent e2e || status=$?
  kill "$server_pid"
  return "$status"
}

# A function that is tested with || or if ignores "set -e", so each part gets its own shell.
start() {
  local name="$1"
  (
    set -euo pipefail
    trap - EXIT
    SECONDS=0
    "$name"
    echo "$SECONDS" >"$logs/$name.time"
  ) >"$logs/$name" 2>&1 &
  pids[$name]=$!
}

finish() {
  local name failed=no
  for name in "$@"; do
    if wait "${pids[$name]}"; then
      echo "ok      $name ($(cat "$logs/$name.time") s)"
      grep -hE '(tests passed|Tests  |^ *[0-9]+ passed|[0-9] possible,)' "$logs/$name" | sed 's/^ */        /' || true
    else
      echo "FAILED  $name"
      cat "$logs/$name"
      failed=yes
    fi
  done
  [[ "$failed" == no ]] || exit 1
}

declare -A pids
start core
start web
finish core web
if [[ "$fast" == no ]]; then
  start sanitizers
  start browser
  finish sanitizers browser
fi
echo "All checks passed."
