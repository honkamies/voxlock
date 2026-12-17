#!/usr/bin/env bash
set -euo pipefail

# VoxLock — Native macOS Apple Silicon (M1/M2/M3/M4 arm64) AU + VST3 + Standalone Builder
# Usage:
#   chmod +x build_macos_arm64.sh
#   ./build_macos_arm64.sh              # Build + test + package into dist/macos-arm64/
#   ./build_macos_arm64.sh --install    # Also install AU & VST3 into ~/Library/Audio/Plug-Ins/

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${SCRIPT_DIR}/build-macos-arm64"
DIST_DIR="${SCRIPT_DIR}/dist/macos-arm64"

echo "=== Configuring VoxLock for macOS Apple Silicon (arm64) ==="
cmake -S "${SCRIPT_DIR}" -B "${BUILD_DIR}" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="arm64" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET="11.0"

echo "=== Building AU (.component), VST3 (.vst3), Standalone (.app) & DSP Tests ==="
cmake --build "${BUILD_DIR}" --config Release \
  --target VoxLock_AU VoxLock_VST3 VoxLock_Standalone VoxLockDspTests \
  --parallel "$(sysctl -n hw.ncpu)"

echo "=== Running Automated DSP Verification Suite ==="
"${BUILD_DIR}/VoxLockDspTests"

echo "=== Packaging & Ad-Hoc Signing for Local Apple Silicon Mac ==="
rm -rf "${DIST_DIR}"
mkdir -p "${DIST_DIR}"

cp -R "${BUILD_DIR}/VoxLock_artefacts/Release/AU/VoxLock.component"        "${DIST_DIR}/VoxLock.component"
cp -R "${BUILD_DIR}/VoxLock_artefacts/Release/VST3/VoxLock.vst3"           "${DIST_DIR}/VoxLock.vst3"
cp -R "${BUILD_DIR}/VoxLock_artefacts/Release/Standalone/VoxLock.app"      "${DIST_DIR}/VoxLock.app"

codesign --force --deep --sign - "${DIST_DIR}/VoxLock.component"
codesign --force --deep --sign - "${DIST_DIR}/VoxLock.vst3"
codesign --force --deep --sign - "${DIST_DIR}/VoxLock.app"

echo "=== Built Apple Silicon Bundles in: ${DIST_DIR} ==="
ls -la "${DIST_DIR}"

if [[ "${1:-}" == "--install" ]]; then
  echo "=== Installing to ~/Library/Audio/Plug-Ins/ ==="
  mkdir -p "${HOME}/Library/Audio/Plug-Ins/Components"
  mkdir -p "${HOME}/Library/Audio/Plug-Ins/VST3"
  rm -rf "${HOME}/Library/Audio/Plug-Ins/Components/VoxLock.component"
  rm -rf "${HOME}/Library/Audio/Plug-Ins/VST3/VoxLock.vst3"
  cp -R "${DIST_DIR}/VoxLock.component" "${HOME}/Library/Audio/Plug-Ins/Components/"
  cp -R "${DIST_DIR}/VoxLock.vst3"      "${HOME}/Library/Audio/Plug-Ins/VST3/"
  # Refresh macOS Audio Unit cache so Logic Pro / GarageBand detects it immediately
  killall -9 AudioComponentRegistrar 2>/dev/null || true
  echo "Installed! Open Logic Pro, Ableton, or Reaper and rescan plugins."
fi
