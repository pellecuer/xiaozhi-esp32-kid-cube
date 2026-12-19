#!/bin/sh
# Télécharge les modèles 3D officiels M5Stack utilisés pour les cotes et les vérifications.
# Ils ne sont pas versionnés ici (licence M5Stack) : ils vont dans ../ref/.
set -e
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
git clone --depth 1 --filter=blob:none --sparse https://github.com/m5stack/M5_Hardware.git "$tmp/hw"
git -C "$tmp/hw" sparse-checkout set --no-cone Products/K128_CoreS3 Products/U031-B_Unit_RFID2 \
    Products/U041-B_Unit_PbHub_v1.1 Products/U006_Unit_Hub
mkdir -p ref
cp "$tmp"/hw/Products/U031-B_Unit_RFID2/Structures/*.stl "$tmp"/hw/Products/U041-B_Unit_PbHub_v1.1/Structures/*.stl \
   "$tmp"/hw/Products/U006_Unit_Hub/Structures/*.stl ref/
# CoreS3.stl contient 15 corps (coque assemblée + pièces éclatées) : on garde
# la coque CoreS3 (corps 0) et la DinBase (corps 1), triés par x minimal.
python3 -I tools/split_cores3.py "$tmp/hw/Products/K128_CoreS3/Structures/CoreS3.stl" ref
rm -rf "$tmp"
echo "ref/ prêt"
