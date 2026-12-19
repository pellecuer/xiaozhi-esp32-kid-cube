"""Vérifie que les pièces de la coque ne touchent ni le module CoreS3 + DinBase officiel,
ni les unités et boutons, et que le module peut être mis en place (descendu 10 mm en
arrière de sa position, puis glissé vers l'avant).

Prérequis : tools/fetch_ref.sh, OpenSCAD, pip install trimesh manifold3d networkx
    python3 tools/verifier_collisions.py
"""
import os
import subprocess
import tempfile

import numpy as np
import trimesh

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCAD = os.path.join(HERE, "cubekid_coque.scad")
EXTRA = ["cale"]
PARTS = ["base", "theme_plate_asm", "lid_asm", "diffuser_asm", "bumper_asm", "clamp_asm", "plunger_asm", "pwr_clip_asm", "pi_tray_asm", "sleeve_asm", "units_ref"]
MXC, WALL, YF, MZC = 44, 3, 11.2, 33   # doivent suivre cubekid_coque.scad

tmp = tempfile.mkdtemp()
procs = [subprocess.Popen(["openscad", "-o", f"{tmp}/{p}.stl", "-D", f'part="{p}"', SCAD],
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) for p in PARTS + EXTRA]
for proc in procs:
    proc.wait()


def load(path):
    m = trimesh.load(path)
    m.merge_vertices()
    return m


def inter(a, b):
    r = trimesh.boolean.intersection([a.copy(), b.copy()], engine="manifold")
    return r.volume if len(r.faces) else 0.0


T = np.array([[1, 0, 0, MXC], [0, -1, 0, WALL + YF], [0, 0, -1, MZC], [0, 0, 0, 1]], float)
ref = [load(os.path.join(HERE, "ref", f)) for f in ("cores3_top.stl", "dinbase.stl")]
for m in ref:
    m.apply_transform(T)
module = trimesh.boolean.union(ref, engine="manifold")
parts = {p: load(f"{tmp}/{p}.stl") for p in PARTS}
units = parts.pop("units_ref").split(only_watertight=False)

ok = True
for name, part in parts.items():
    v = inter(module, part)
    ok &= v < 0.01
    print(f"module / {name:13s} {v:8.2f} mm3")
for u in units:
    for name, part in parts.items():
        v = inter(u, part)
        if v > 0.01:
            ok = False
            print(f"unité {u.bounds.round(0).tolist()} / {name}: {v:.2f} mm3")
names = list(parts)
for i, n1 in enumerate(names):
    for n2 in names[i + 1:]:
        if {n1, n2} == {"bumper_asm", "sleeve_asm"}:   # deux variantes, l'une ou l'autre
            continue
        v = inter(parts[n1], parts[n2])
        if v > 0.01:
            ok = False
            print(f"pièces {n1} / {n2}: {v:.2f} mm3")
obstacles = trimesh.boolean.union([parts["base"], parts["plunger_asm"]], engine="manifold")
for dy, dz in [(10, z) for z in range(0, 40, 2)] + [(y, 0) for y in range(0, 11, 2)]:
    m = module.copy()
    m.apply_translation([0, dy, dz])
    if inter(m, obstacles) > 0.01:
        ok = False
        print(f"mise en place bloquée en dy={dy} dz={dz}")
# cale d'inclinaison : la boîte en coque souple posée dessus (repère cale_frame du .scad)
TILT, CALE_MIN, SLV_T, PIV = 12.0, 2.5, 2.0, 120 + 4.0 + 3   # doivent suivre cubekid_coque.scad
a = np.radians(-TILT)
R = np.array([[1, 0, 0, 0], [0, np.cos(a), -np.sin(a), 0], [0, np.sin(a), np.cos(a), 0], [0, 0, 0, 1]])
def tr(x, y, z):
    m = np.eye(4); m[:3, 3] = [x, y, z]; return m
Tc = tr(0, PIV, CALE_MIN) @ R @ tr(0, -PIV, SLV_T)
cale = load(f"{tmp}/cale.stl")
for name in ("base", "sleeve_asm", "bumper_asm", "pi_tray_asm", "plunger_asm"):
    m = parts[name].copy(); m.apply_transform(Tc @ tr(0, 0, 0.05))   # posée : contact plan contre plan
    v = inter(cale, m)
    ok &= v < 0.01
    print(f"cale / {name:13s} {v:8.2f} mm3")
m = parts["sleeve_asm"].copy(); m.apply_transform(Tc @ tr(0, 0, -0.3))
print("coque souple posée sur la cale :", "oui" if inter(cale, m) > 1 else "NON (elle flotte)")
print("OK : aucune collision" if ok else "ÉCHEC")
