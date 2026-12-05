#!/usr/bin/env bash
# Compila la versione Linux di DMX V2 (chiamato dal progetto DmxV2_Linux della soluzione Windows,
# oppure a mano dal terminale di Ubuntu):  bash scripts/build-linux.sh [debug|release]
set -euo pipefail
cfg="${1:-debug}"
case "$cfg" in debug|release) ;; *) echo "uso: $0 [debug|release]" >&2; exit 2 ;; esac
cd "$(dirname "$0")/.."

if ! command -v cmake >/dev/null 2>&1 || ! command -v ninja >/dev/null 2>&1 || [ ! -f /opt/fltk-1.4/build/FLTKConfig.cmake ]; then
  echo "DmxV2_Linux: Ubuntu non e' ancora pronto (manca cmake, ninja o FLTK 1.4)." >&2
  echo "Apri il terminale di Ubuntu ed esegui una volta:" >&2
  echo "  bash $(pwd)/scripts/setup-wsl.sh" >&2
  exit 1
fi

cmake --preset "linux-$cfg" >/dev/null
cmake --build --preset "linux-$cfg"
echo "Versione Linux pronta: $(pwd)/out/build/linux-$cfg/DmxV2"
