#!/usr/bin/env bash
# Avvia la versione Linux compilata (in WSL la finestra compare sul desktop di Windows tramite WSLg)
set -euo pipefail
cfg="${1:-debug}"
cd "$(dirname "$0")/../out/build/linux-$cfg"
exec ./DmxV2
