#!/usr/bin/env bash
# Install the pinned development tools into .tools. Nothing outside this folder changes.
#
#   scripts/install-tools.sh            Node.js and the Python tools
#   scripts/install-tools.sh python     only the Python tools, when a suitable Node.js is installed
#
# PYTHON chooses the Python used for the tools (3.12 or newer).
set -euo pipefail

NODE_VERSION="v26.15.0"
declare -A NODE_SHA256=(
  [linux-x64]="8cca2e7a67e8e7d21ba7929638b18c5ad1c77a3229c1105b687dd1522b7c3fc6"
  [linux-arm64]="9e5b85bcf94d014fa1790a3215f9d72974ad5832fa9f9b9459fa01d415fd30af"
)

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
tools="$root/.tools"
mkdir -p "$tools"

install_node() {
  local platform archive tmp
  case "$(uname -s)-$(uname -m)" in
    Linux-x86_64) platform="linux-x64" ;;
    Linux-aarch64) platform="linux-arm64" ;;
    *) echo "unsupported platform: $(uname -s)-$(uname -m)" >&2; exit 2 ;;
  esac
  if [[ -x "$tools/node/bin/node" && "$("$tools/node/bin/node" --version)" == "$NODE_VERSION" ]]; then
    echo "Node.js $NODE_VERSION is already installed"
    return
  fi
  archive="node-$NODE_VERSION-$platform.tar.xz"
  tmp="$(mktemp -d)"
  # shellcheck disable=SC2064
  trap "rm -rf '$tmp'" EXIT
  echo "Downloading $archive"
  curl -fsSL --proto '=https' "https://nodejs.org/dist/$NODE_VERSION/$archive" -o "$tmp/$archive"
  echo "${NODE_SHA256[$platform]}  $tmp/$archive" | sha256sum --check --quiet
  rm -rf "$tools/node"
  mkdir -p "$tools/node"
  tar -xJf "$tmp/$archive" -C "$tools/node" --strip-components=1
  echo "Installed Node.js $NODE_VERSION"
}

install_python_tools() {
  local python="${PYTHON:-python3}"
  "$python" -c 'import sys; sys.exit(sys.version_info < (3, 12))' ||
    { echo "Python 3.12 or newer is needed; set PYTHON to choose one" >&2; exit 2; }
  [[ -x "$tools/venv/bin/python" ]] || "$python" -m venv "$tools/venv"
  "$tools/venv/bin/python" -m pip install --quiet --disable-pip-version-check \
    --require-hashes --only-binary :all: -r "$root/scripts/requirements.txt"
  echo "Installed the Python tools"
}

case "${1:-all}" in
  all) install_node; install_python_tools ;;
  python) install_python_tools ;;
  *) echo "usage: scripts/install-tools.sh [python]" >&2; exit 2 ;;
esac
