#!/bin/sh
# Régénère tous les STL d'impression dans stl/ (OpenSCAD 2021.01 ou plus récent).
cd "$(dirname "$0")"
mkdir -p stl
for p in base lid diffuser bumper sleeve clamp plunger pwr_clip pi_tray pi_blank test_coupon poignee pochette pochette_capuchon cale; do
    openscad -o "stl/$p.stl" -D "part=\"$p\"" cubekid_coque.scad &
done
wait
for t in sobre licorne etoiles feuilles vierge; do
    openscad -o "stl/plaque_$t.stl" -D 'part="theme_plate"' -D "THEME=\"$t\"" cubekid_coque.scad &
done
wait
