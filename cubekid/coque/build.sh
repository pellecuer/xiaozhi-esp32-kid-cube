#!/bin/sh
# Régénère tous les STL d'impression dans stl/ (OpenSCAD 2021.01 ou plus récent).
cd "$(dirname "$0")"
mkdir -p stl
for p in base lid diffuser bumper clamp plunger pi_tray pi_blank test_coupon; do
    openscad -o "stl/$p.stl" -D "part=\"$p\"" cubekid_coque.scad &
done
wait
