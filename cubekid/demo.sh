#!/usr/bin/env bash
# CubeKid: pick a demo in a list, the box gets it. No command to type.
#
#   cubekid/demo.sh              opens the list (a window if zenity is there, otherwise in the terminal)
#   cubekid/demo.sh boite_a_jeux loads that demo straight away
#   cubekid/demo.sh --raccourci  adds "Démos CubeKid" to the applications menu
#
# Each demo is compiled once into ~/.cache/cubekid-demo, so loading it again later only takes the upload.
# The box is looked for on /dev/ttyACM0, then on the other /dev/ttyACM* ports (CUBEKID_PORT to force one).

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SKETCHES="$HERE/hardware-tests"
CLI="${ARDUINO_CLI:-$HOME/.local/bin/arduino-cli}"
[ -x "$CLI" ] || CLI="$(command -v arduino-cli || true)"
FQBN="esp32:esp32:m5stack_cores3"
CACHE="${XDG_CACHE_HOME:-$HOME/.cache}/cubekid-demo"

# folder|name shown in the list. The game box comes first: it holds most of the demos at once.
DEMOS=(
  "boite_a_jeux|Boîte à jeux : les 22 jeux, Appeler papa et Messages, dans un menu sur l'écran"
  "app_parent|App parent (sur le PC, pas sur la boîte)"
  "appel_papa|Cartes « Appeler papa » et « J'ai besoin de toi » (lecteur RFID2, PC)"
  "messages_famille|Messages de la famille par Telegram (PC)"
  "kaleidoscope|Kaléidoscope musical"
  "piano_lumineux|Piano lumineux"
  "dessin_magique|Dessin magique"
  "calculer|Calculer"
  "nombre_mystere|Nombre mystère"
  "marchande|Marchande"
  "feu_artifice|Feu d'artifice"
  "couleurs_echo|Couleurs en écho"
  "batterie|Batterie"
  "peinture_lumineuse|Peinture lumineuse"
  "aquarium|Aquarium"
  "toupie|Toupie"
  "bille_qui_roule|Bille qui roule"
  "boite_secouee|Boîte qu'on secoue"
  "ciel_magique|Ciel magique"
  "harpe_magique|Harpe magique"
  "souffle_magique|Souffle magique"
  "perroquet_rigolo|Perroquet rigolo"
  "boussole_tresor|Boussole au trésor"
  "cartes_magiques|Cartes magiques (lecteur RFID2)"
  "cameleon|Caméléon (caméra)"
  "sable_magique|Sable magique"
  "etat_batterie|Niveau de la batterie"
  "animations_leds|Ambiances de la bande LED"
  "leds_voix|La bande LED suit la voix"
  "test_rfid|Test du lecteur de cartes"
  "test_leds|Test de la bande LED"
  "test_boutons_pbhub|Test des boutons arcade (PbHub)"
)

say() { printf '\n\033[1m%s\033[0m\n' "$*"; }
fail() {
  printf '\n\033[31m%s\033[0m\n' "$*" >&2
  if [ -n "${CUBEKID_WINDOW:-}" ]; then read -r -p "Appuie sur Entrée pour fermer. " _; fi
  exit 1
}

if [ "${1:-}" = "--raccourci" ]; then
  apps="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
  mkdir -p "$apps"
  cat >"$apps/cubekid-demo.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=Démos CubeKid
Comment=Charger une démo sur la boîte CubeKid
Exec=env CUBEKID_WINDOW=1 "$HERE/demo.sh"
Terminal=true
Icon=applications-games
Categories=Education;
EOF
  say "« Démos CubeKid » est dans le menu des applications."
  exit 0
fi

[ -n "$CLI" ] || fail "arduino-cli est introuvable (attendu dans ~/.local/bin)."

name_of() {
  local d
  for d in "${DEMOS[@]}"; do [ "${d%%|*}" = "$1" ] && { echo "${d#*|}"; return; }; done
  return 1
}

choose() {
  local d i=1
  if command -v zenity >/dev/null && [ -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then
    local args=()
    for d in "${DEMOS[@]}"; do args+=("${d%%|*}" "${d#*|}"); done
    zenity --list --title="Démos CubeKid" --text="Quelle démo charger sur la boîte ?" \
      --column=id --column=Démo --hide-column=1 --print-column=1 --width=640 --height=620 "${args[@]}" 2>/dev/null
    return
  fi
  say "Quelle démo charger sur la boîte ?" >&2
  for d in "${DEMOS[@]}"; do printf '%3d  %s\n' "$i" "${d#*|}" >&2; i=$((i + 1)); done
  read -r -p "Numéro : " i
  [[ "$i" =~ ^[0-9]+$ ]] && [ "$i" -ge 1 ] && [ "$i" -le "${#DEMOS[@]}" ] || fail "Numéro inconnu."
  d="${DEMOS[$((i - 1))]}"
  echo "${d%%|*}"
}

demo="${1:-$(choose)}"
[ -n "$demo" ] || exit 0
title="$(name_of "$demo")" || fail "Démo inconnue : $demo"

if [ "$demo" = app_parent ]; then  # served by the CubeKid service (Docker), not by the box
  say "Démarrage du service CubeKid…"
  (cd "$HERE" && docker compose up -d) || fail "Docker n'a pas pu démarrer le service CubeKid."
  for _ in $(seq 30); do curl -fs http://localhost:8090/health >/dev/null && break; sleep 1; done
  xdg-open http://localhost:8090/parent >/dev/null 2>&1 || true
  say "L'app parent : http://localhost:8090/parent (depuis un téléphone : http://$(hostname -I | awk '{print $1}'):8090/parent)"
  [ -n "${CUBEKID_WINDOW:-}" ] && read -r -p "Appuie sur Entrée pour fermer. " _
  exit 0
fi
[ -f "$SKETCHES/$demo/$demo.ino" ] || fail "Dossier introuvable : $SKETCHES/$demo"

port="${CUBEKID_PORT:-}"
if [ -z "$port" ]; then
  for p in /dev/ttyACM0 /dev/ttyACM*; do [ -e "$p" ] && { port="$p"; break; }; done
fi
[ -n "$port" ] || fail "La boîte n'est pas branchée : branche-la en USB-C (câble qui transmet les données)."

options=()
# The game box holds more than 3 MB: its own partitions.csv (6 MB app, NVS in the usual place).
[ "$demo" = boite_a_jeux ] && options=(--board-options PartitionScheme=custom)

say "Chargement de « $title » sur $port…"
"$CLI" compile --upload -p "$port" --fqbn "$FQBN" "${options[@]}" --build-path "$CACHE/$demo" "$SKETCHES/$demo" \
  || fail "Le chargement n'a pas marché. Si la boîte ne répond pas, maintiens son bouton reset 2 secondes (LED verte), puis relance."
say "C'est prêt : « $title » tourne sur la boîte."
[ -n "${CUBEKID_WINDOW:-}" ] && read -r -p "Appuie sur Entrée pour fermer. " _
exit 0
