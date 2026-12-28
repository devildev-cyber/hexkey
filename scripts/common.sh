# Shared by the other scripts. Sets $root, $python and the Node.js to use.
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
unset VIRTUAL_ENV PYTHONPATH
cd "$root"

python="$root/.tools/venv/bin/python"
[[ -x "$root/.tools/node/bin/node" ]] && PATH="$root/.tools/node/bin:$PATH"
jobs="${HEXKEY_JOBS:-2}"

need_node() {
  node -e 'const [a, b] = process.versions.node.split(".").map(Number);
           process.exit(a > 22 || (a === 22 && b >= 13) ? 0 : 1)' 2>/dev/null || {
    echo "Node.js 22.13 or newer is needed. scripts/install-tools.sh installs one." >&2
    exit 2
  }
}

# Install exactly what the lock file says, but only when it has changed.
install_web_packages() {
  local mark="web/node_modules/.hexkey-lock"
  if ! cmp -s web/package-lock.json "$mark"; then
    npm --prefix web ci --no-audit --no-fund --silent
    cp web/package-lock.json "$mark"
  fi
}

build_core() {
  cmake -S . -B "$1" -DHEXKEY_STRICT=ON "${@:2}" >/dev/null
  cmake --build "$1" --parallel "$jobs"
}
