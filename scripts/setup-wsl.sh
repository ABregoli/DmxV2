#!/usr/bin/env bash
# Prepara Ubuntu (WSL o Linux vero) per compilare DMX V2:
# strumenti di compilazione, librerie X11 e FLTK 1.4 compilato in /opt/fltk-1.4/build
# (la cartella che CMakePresets.json usa come FLTK_DIR per i preset "linux-*").
#
# Uso, dal terminale di Ubuntu:
#   bash /mnt/c/Progetti/ProgettiVari/DMX/V2/SW/scripts/setup-wsl.sh
set -euo pipefail

FLTK_TAG="${FLTK_TAG:-release-1.4.5}"
PREFIX=/opt/fltk-1.4

echo "== Pacchetti di sistema (serve la password di Ubuntu)"
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build git gdb rsync zip \
  libx11-dev libxext-dev libxft-dev libxinerama-dev libxcursor-dev libxrender-dev \
  libxfixes-dev libfontconfig1-dev libfreetype-dev

echo "== FLTK ${FLTK_TAG} in ${PREFIX}"
sudo mkdir -p "$PREFIX"
sudo chown "$(id -u):$(id -g)" "$PREFIX"
if [ ! -d "$PREFIX/src/.git" ]; then
  git clone --depth 1 --branch "$FLTK_TAG" https://github.com/fltk/fltk.git "$PREFIX/src"
fi
# solo X11 (con Xft per caratteri nitidi e scala dell'interfaccia): funziona su WSLg e su qualsiasi desktop Linux
cmake -S "$PREFIX/src" -B "$PREFIX/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DFLTK_BACKEND_WAYLAND=OFF -DFLTK_USE_XFT=ON -DFLTK_GRAPHICS_CAIRO=OFF -DFLTK_USE_PANGO=OFF -DFLTK_BUILD_GL=OFF \
  -DFLTK_BUILD_TEST=OFF -DFLTK_BUILD_EXAMPLES=OFF -DFLTK_BUILD_FLUID=OFF \
  -DFLTK_BUILD_FLTK_OPTIONS=OFF -DFLTK_BUILD_HTML_DOCS=OFF -DFLTK_BUILD_PDF_DOCS=OFF \
  -DCMAKE_POSITION_INDEPENDENT_CODE=ON
cmake --build "$PREFIX/build"

echo
echo "Fatto. FLTK_DIR = $PREFIX/build"
echo "Per usare l'adattatore USB-RS485 dentro WSL vedi il README (usbipd)."
