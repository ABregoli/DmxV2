#!/usr/bin/env bash
# Installazione di DMX V2 su Linux con un solo comando:
#
#   curl -fsSL https://raw.githubusercontent.com/ABregoli/DmxV2/main/scripts/get-dmxv2.sh | bash
#
# Opzioni (dopo "bash -s --"):
#   --system      installa per tutti gli utenti in /usr/local (chiede la password)
#   --source      compila dai sorgenti invece di scaricare il pacchetto pronto
#   --uninstall   rimuove il programma
# es.:  curl -fsSL .../get-dmxv2.sh | bash -s -- --system
set -euo pipefail

REPO="ABregoli/DmxV2"
PKG_URL="https://github.com/$REPO/releases/latest/download/DmxV2-linux-x64.tar.gz"
SRC_URL="https://github.com/$REPO/archive/refs/heads/main.tar.gz"

inst_args=()
from_source=0
for a in "$@"; do
  case "$a" in
    --source) from_source=1 ;;
    --system|--uninstall) inst_args+=("$a") ;;
    *) echo "opzione sconosciuta: $a" >&2; exit 2 ;;
  esac
done

say() { printf '\n== %s\n' "$*"; }
fetch() {  # url file
  if command -v curl >/dev/null 2>&1; then curl -fL --progress-bar "$1" -o "$2"
  elif command -v wget >/dev/null 2>&1; then wget -q --show-progress "$1" -O "$2"
  else echo "Serve curl o wget." >&2; exit 1; fi
}

work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

if [[ " ${inst_args[*]-} " == *" --uninstall "* ]]; then
  fetch "https://raw.githubusercontent.com/$REPO/main/scripts/install-linux.sh" "$work/install.sh"
  bash "$work/install.sh" "${inst_args[@]}"
  exit 0
fi

if [ "$from_source" = 0 ] && [ "$(uname -m)" != "x86_64" ]; then
  echo "Il pacchetto pronto è solo per PC x86_64 (questo è $(uname -m)): compilo dai sorgenti."
  from_source=1
fi

if [ "$from_source" = 0 ]; then
  say "Scarico l'ultima versione di DMX V2"
  if ! fetch "$PKG_URL" "$work/dmxv2.tar.gz" 2>/dev/null; then
    echo "Nessun pacchetto pronto disponibile (Release non ancora pubblicata): compilo dai sorgenti."
    from_source=1
  fi
fi

if [ "$from_source" = 0 ]; then
  tar -xzf "$work/dmxv2.tar.gz" -C "$work"
  # il pacchetto è compilato su Ubuntu 24.04: su sistemi più vecchi la libc non basta
  if ! out="$("$work/DmxV2/dmxcli" profiles 2>&1 >/dev/null)" && grep -q "GLIBC" <<<"$out"; then
    echo "Questo sistema è troppo vecchio per il pacchetto pronto ($(ldd --version 2>/dev/null | head -1))."
    echo "Passo alla compilazione dai sorgenti."
    from_source=1
  else
    say "Installo"
    bash "$work/DmxV2/install.sh" "${inst_args[@]}"
    exit 0
  fi
fi

# ---- compilazione dai sorgenti (Ubuntu/Debian/Mint/Pop!_OS)
if ! command -v apt-get >/dev/null 2>&1; then
  echo "La compilazione automatica supporta solo le distribuzioni con apt (Ubuntu, Debian, Mint...)." >&2
  echo "Vedi il README: https://github.com/$REPO" >&2
  exit 1
fi
say "Scarico i sorgenti"
fetch "$SRC_URL" "$work/src.tar.gz"
tar -xzf "$work/src.tar.gz" -C "$work"
src=""
for d in "$work"/*/; do src="${d%/}"; done   # unica cartella estratta (es. DmxV2-main)
[ -n "$src" ] && [ -f "$src/scripts/setup-wsl.sh" ] || { echo "Sorgenti non validi" >&2; exit 1; }
say "Preparo il sistema (compilatore, librerie, FLTK 1.4: 5-10 minuti)"
if [ -r /dev/tty ]; then bash "$src/scripts/setup-wsl.sh" < /dev/tty; else bash "$src/scripts/setup-wsl.sh"; fi
say "Compilo"
bash "$src/scripts/build-linux.sh" release
say "Installo"
bash "$src/scripts/install-linux.sh" "${inst_args[@]}"
