"""Relève les ouvertures des faces latérales de la CoreS3 + DinBase sur les STL officiels.

Lance des rayons perpendiculaires à chaque face (pas de 0,2 mm) et liste les zones où le
rayon traverse la paroi. Prérequis : tools/fetch_ref.sh, puis
    pip install trimesh scipy networkx
    python3 tools/relever_ouvertures.py
Repère : celui des STL M5Stack (voir m5stack_cotes.scad).
"""
import numpy as np
import trimesh
from scipy import ndimage

RES = 0.2
RANGE = {0: (-28, 28), 1: (-21, 12), 2: (-28, 28)}
# nom : (direction du rayon, départ, axes de la face)
FACES = {
    "gauche (x-)": (np.array([1, 0, 0]), -40, (2, 1)),
    "droite (x+)": (np.array([-1, 0, 0]), 40, (2, 1)),
    "haut (z-)": (np.array([0, 0, 1]), -40, (0, 1)),
    "bas (z+)": (np.array([0, 0, -1]), 40, (0, 1)),
}

mesh = trimesh.util.concatenate([trimesh.load("ref/cores3_top.stl"), trimesh.load("ref/dinbase.stl")])
caster = trimesh.ray.ray_triangle.RayMeshIntersector(mesh)
for name, (direction, start, (a, b)) in FACES.items():
    ua, ub = np.arange(*RANGE[a], RES), np.arange(*RANGE[b], RES)
    A, B = np.meshgrid(ua, ub)
    origins = np.zeros((A.size, 3))
    axis = int(np.argmax(np.abs(direction)))
    origins[:, axis], origins[:, a], origins[:, b] = start, A.ravel(), B.ravel()
    _, ray, loc = caster.intersects_id(origins, np.tile(direction, (len(origins), 1)),
                                       multiple_hits=False, return_locations=True)
    depth = np.full(len(origins), 99.0)
    depth[ray] = np.abs(loc[:, axis] - start)
    depth = depth.reshape(A.shape)
    opening = depth >= depth.min() + 2.5   # le rayon passe la paroi (2,5 mm)
    labels, _ = ndimage.label(opening)
    print(f"== face {name}")
    for rows, cols in ndimage.find_objects(labels):
        h, w = (rows.stop - rows.start) * RES, (cols.stop - cols.start) * RES
        if h * w < 1.0 or w > 50:
            continue
        a0, a1 = RANGE[a][0] + cols.start * RES, RANGE[a][0] + cols.stop * RES
        b0, b1 = RANGE[b][0] + rows.start * RES, RANGE[b][0] + rows.stop * RES
        print(f"  {'xyz'[a]} {a0:6.1f} .. {a1:6.1f}   y {b0:6.1f} .. {b1:6.1f}   ({w:.1f} x {h:.1f} mm)")
