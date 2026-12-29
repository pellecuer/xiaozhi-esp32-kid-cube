"""Vérifie que les pièces de la coque « pupitre » ne touchent ni le module CoreS3 + DinBase
officiel (basculé sur la pente), ni les unités et boutons, et que le module
peut être mis en place par l'ouverture du bas du capot.

Prérequis : tools/fetch_ref.sh, OpenSCAD, pip install trimesh manifold3d networkx
    python3 tools/verifier_collisions.py            # vérifie
    python3 tools/verifier_collisions.py --export   # écrit aussi ref/module_pose.stl (rendus, non versionné)
"""
import os
import subprocess
import sys
import tempfile

import numpy as np
import trimesh

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCAD = os.path.join(HERE, "cubekid_coque.scad")
PARTS = ["socle", "capot_asm", "diffuser_asm", "theme_plate_asm", "bumper_asm", "sleeve_asm", "clamp_asm",
         "plunger_asm", "pwr_clip_asm", "facade_asm", "nest_liner_asm", "trappe_asm", "bumps_asm", "plinth_asm", "drawer_asm", "units_ref"]

# doivent suivre cubekid_coque.scad
WALL, YF, MXC, MZC = 3.0, 11.2, 44.0, 33.0
SH, ZS, TILT, S_C = 90.0, 62.0, 50.0, 32.0


def rx(deg):
    a = np.radians(deg)
    return np.array([[1, 0, 0, 0], [0, np.cos(a), -np.sin(a), 0], [0, np.sin(a), np.cos(a), 0], [0, 0, 0, 1]])


def tr(x, y, z):
    m = np.eye(4)
    m[:3, 3] = [x, y, z]
    return m


t = np.radians(TILT)
F_IN = (SH + S_C * np.cos(t) + WALL * np.sin(t), ZS + S_C * np.sin(t) - WALL * np.cos(t))
MOD_TF = tr(0, F_IN[0], F_IN[1]) @ rx(-(90 - TILT)) @ tr(0, -WALL + 0.1, -MZC)   # 0.1 = MOD_GAP
FLAT = np.array([[1, 0, 0, MXC], [0, -1, 0, WALL + YF], [0, 0, -1, MZC], [0, 0, 0, 1]], float)

tmp = tempfile.mkdtemp()
procs = [subprocess.Popen(["openscad", "-o", f"{tmp}/{p}.stl", "-D", f'part="{p}"', SCAD],
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) for p in PARTS]
for proc in procs:
    proc.wait()


def load(path):
    m = trimesh.load(path)
    m.merge_vertices()
    return m


def inter(a, b):
    r = trimesh.boolean.intersection([a.copy(), b.copy()], engine="manifold")
    return r.volume if len(r.faces) else 0.0


ref = [load(os.path.join(HERE, "ref", f)) for f in ("cores3_top.stl", "dinbase.stl")]
for m in ref:
    m.apply_transform(MOD_TF @ FLAT)
module = trimesh.boolean.union(ref, engine="manifold")
if "--export" in sys.argv:
    module.export(os.path.join(HERE, "ref", "module_pose.stl"))
parts = {p: load(f"{tmp}/{p}.stl") for p in PARTS}
units = parts.pop("units_ref").split(only_watertight=False)

ok = True
for name, part in parts.items():
    v = inter(module, part)
    ok &= v < 0.01
    print(f"module / {name:16s} {v:8.2f} mm3")
for u in units:
    for name, part in parts.items():
        v = inter(u, part)
        if v > 0.01:
            ok = False
            print(f"unité {u.bounds.round(0).tolist()} / {name}: {v:.2f} mm3")
    v = inter(u, module)
    if v > 0.01:
        ok = False
        print(f"unité {u.bounds.round(0).tolist()} / module: {v:.2f} mm3")
names = list(parts)
for i, n1 in enumerate(names):
    for n2 in names[i + 1:]:
        if {n1, n2} == {"bumper_asm", "sleeve_asm"}:   # deux variantes, l'une ou l'autre
            continue
        if {n1, n2} == {"sleeve_asm", "bumps_asm"}:   # deux options qui s'excluent
            continue
        if {n1, n2} & {"plinth_asm", "drawer_asm"} and {n1, n2} & {"bumper_asm", "sleeve_asm"}:
            continue   # avec le socle-tiroir, le pare-chocs passe dessous et la coque souple ne sert pas
        v = inter(parts[n1], parts[n2])
        if v > 0.01:
            ok = False
            print(f"pièces {n1} / {n2}: {v:.2f} mm3")
# mise en place : capot posé à l'envers, le module entre par l'ouverture du bas
# (mouvement vertical dans le repère de la boîte), avant la pose de la bride
obstacles = trimesh.boolean.union([parts["capot_asm"], parts["plunger_asm"], parts["pwr_clip_asm"]], engine="manifold")
for d in range(0, 62, 2):
    m = module.copy()
    m.apply_translation([0, 0, -d])
    if inter(m, obstacles) > 0.01:
        ok = False
        print(f"mise en place bloquée à {d} mm de sa position")
print("OK : aucune collision" if ok else "ÉCHEC")
