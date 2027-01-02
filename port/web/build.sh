#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BUILD_DIR="${1:-${ROOT_DIR}/port/build-web}"

if ! command -v emcmake >/dev/null 2>&1; then
  for candidate in "${EMSDK:-}" "${HOME}/.emsdk" "${HOME}/emsdk" "/opt/emsdk"; do
    if [[ -n "${candidate}" && -f "${candidate}/emsdk_env.sh" ]]; then
      # shellcheck disable=SC1090
      EMSDK_QUIET=1 source "${candidate}/emsdk_env.sh"
      break
    fi
  done
fi

if ! command -v emcmake >/dev/null 2>&1; then
  echo "Error: Emscripten (emcmake) not found in PATH or ~/.emsdk." >&2
  echo "Install emsdk: https://emscripten.org/docs/getting_started/downloads.html" >&2
  exit 1
fi

GEN_ARGS=()
if command -v ninja >/dev/null 2>&1; then
  GEN_ARGS=(-G Ninja)
fi

emcmake cmake -S "${ROOT_DIR}/port" -B "${BUILD_DIR}" "${GEN_ARGS[@]}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_DIR}" -j"$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)"

echo ""
echo "Clean-room Web bundle staged in: ${BUILD_DIR}/dist"
echo "Serve locally with: python3 port/web/serve.py"
