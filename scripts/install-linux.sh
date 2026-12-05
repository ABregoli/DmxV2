#!/usr/bin/env bash
# Installa DMX V2 su Linux: eseguibili, profili, voce nel menu delle applicazioni con icona.
#
#   bash install.sh              -> per l'utente corrente, in ~/.local (non serve sudo)
#   bash install.sh --system     -> per tutti gli utenti, in /usr/local (chiede la password)
#   bash install.sh --uninstall  [--system]  -> rimuove
#
# Funziona sia dalla cartella del pacchetto scaricato (DmxV2-linux-x64.tar.gz)
# sia dalla cartella dei sorgenti dopo la compilazione (cerca out/build/linux-release).
set -euo pipefail

here="$(cd "$(dirname "$0")" && pwd)"
prefix="$HOME/.local"
sudo_cmd=""
uninstall=0
for a in "$@"; do
  case "$a" in
    --system) prefix="/usr/local"; sudo_cmd="sudo" ;;
    --uninstall) uninstall=1 ;;
    -h|--help) sed -n '2,10p' "$0"; exit 0 ;;
    *) echo "opzione sconosciuta: $a" >&2; exit 2 ;;
  esac
done

bin="$prefix/bin"
share="$prefix/share"

if [ "$uninstall" = 1 ]; then
  $sudo_cmd rm -f "$bin/DmxV2" "$bin/dmxcli" "$share/applications/dmxv2.desktop" \
                  "$share/icons/hicolor/scalable/apps/dmxv2.svg" "$share/icons/hicolor/128x128/apps/dmxv2.png"
  $sudo_cmd rm -rf "$share/dmxv2"
  command -v update-desktop-database >/dev/null && $sudo_cmd update-desktop-database "$share/applications" 2>/dev/null || true
  echo "DMX V2 rimosso da $prefix (show e impostazioni restano in ~/.config/dmxv2)."
  exit 0
fi

# dove sono i file da installare: pacchetto (tutto nella stessa cartella) o sorgenti compilati
find_file() {  # $1 nome, poi cartelle candidate
  local name="$1"; shift
  for d in "$@"; do [ -f "$d/$name" ] && { echo "$d/$name"; return 0; }; done
  return 1
}
root="$here"; [ -f "$here/../CMakeLists.txt" ] && root="$(cd "$here/.." && pwd)"
bdirs=("$here" "$root/out/build/linux-release" "$root/out/build/linux-debug" "$root/build")
pdirs=("$here" "$root/packaging/linux")

app="$(find_file DmxV2 "${bdirs[@]}")" || { echo "DmxV2 non trovato: compila prima (bash scripts/build-linux.sh release)" >&2; exit 1; }
cli="$(find_file dmxcli "${bdirs[@]}" || true)"
prof="$(find_file profiles.json "$here" "$root" || true)"
desk="$(find_file dmxv2.desktop "${pdirs[@]}")"
icon="$(find_file dmxv2.svg "${pdirs[@]}")"
png="$(find_file dmxv2-128.png "${pdirs[@]}" || true)"

echo "Installo in $prefix ..."
$sudo_cmd install -d "$bin" "$share/dmxv2" "$share/applications" "$share/icons/hicolor/scalable/apps" "$share/icons/hicolor/128x128/apps"
$sudo_cmd install -m 755 "$app" "$bin/DmxV2"
[ -n "$cli" ] && $sudo_cmd install -m 755 "$cli" "$bin/dmxcli"
[ -n "$prof" ] && $sudo_cmd install -m 644 "$prof" "$share/dmxv2/profiles.json"
# nel file .desktop il percorso completo, così funziona anche se ~/.local/bin non è nel PATH
tmp="$(mktemp)"
sed "s|^Exec=DmxV2|Exec=$bin/DmxV2|" "$desk" > "$tmp"
$sudo_cmd install -m 644 "$tmp" "$share/applications/dmxv2.desktop"
rm -f "$tmp"
$sudo_cmd install -m 644 "$icon" "$share/icons/hicolor/scalable/apps/dmxv2.svg"
[ -n "$png" ] && $sudo_cmd install -m 644 "$png" "$share/icons/hicolor/128x128/apps/dmxv2.png"
command -v update-desktop-database >/dev/null && $sudo_cmd update-desktop-database "$share/applications" 2>/dev/null || true
command -v gtk-update-icon-cache >/dev/null && $sudo_cmd gtk-update-icon-cache -q "$share/icons/hicolor" 2>/dev/null || true

# accesso alla porta seriale /dev/ttyUSB*
grp=dialout; getent group dialout >/dev/null || grp=uucp   # Arch/Manjaro usano "uucp"
if ! id -nG "$USER" | tr ' ' '\n' | grep -qx "$grp"; then
  echo
  echo "Per usare l'adattatore USB-RS485 l'utente deve far parte del gruppo '$grp'."
  ans="n"
  # con "curl ... | bash" lo standard input è lo script stesso: la risposta si legge dal terminale
  if [ -r /dev/tty ]; then
    read -r -p "Aggiungo $USER al gruppo $grp adesso? [S/n] " ans < /dev/tty || ans="n"
  else
    echo "Esegui: sudo usermod -aG $grp $USER   (poi esci e rientra nella sessione)"
  fi
  if [ -z "$ans" ] || [[ "$ans" =~ ^[SsYy] ]]; then
    sudo usermod -aG "$grp" "$USER" < /dev/tty && echo "Fatto: esci e rientra nella sessione perché abbia effetto."
  fi
fi

echo
echo "DMX V2 installato. Lo trovi nel menu delle applicazioni oppure lancia: $bin/DmxV2"
case ":$PATH:" in *":$bin:"*) ;; *) echo "(Nota: $bin non è nel PATH; il menu funziona comunque.)" ;; esac
