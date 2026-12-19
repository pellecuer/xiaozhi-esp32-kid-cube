#!/bin/sh
# Régénère tous les STL d'impression dans stl/ (OpenSCAD 2021.01 ou plus récent).
cd "$(dirname "$0")"
mkdir -p stl
for p in socle capot diffuser bumper sleeve clamp plunger pwr_clip pi_tray pi_blank test_coupon pochette pochette_capuchon rail; do
    openscad -o "stl/$p.stl" -D "part=\"$p\"" cubekid_coque.scad &
done
wait
for t in sobre licorne etoiles feuilles vierge; do
    openscad -o "stl/plaque_$t.stl" -D 'part="theme_plate"' -D "THEME=\"$t\"" cubekid_coque.scad &
    openscad -o "stl/sacoche_g_$t.stl" -D 'part="sacoche"' -D 'SIDE=0' -D "THEME=\"$t\"" cubekid_coque.scad &
    openscad -o "stl/sacoche_d_$t.stl" -D 'part="sacoche"' -D 'SIDE=1' -D "THEME=\"$t\"" cubekid_coque.scad &
done
wait
