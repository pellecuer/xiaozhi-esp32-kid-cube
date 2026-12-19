"""Extrait la coque CoreS3 et la DinBase assemblées du STL officiel (pip install trimesh networkx)."""
import sys
import trimesh

src, out = sys.argv[1], sys.argv[2]
bodies = sorted(trimesh.load(src).split(only_watertight=False), key=lambda b: b.bounds[0][0])
bodies[0].export(f"{out}/cores3_top.stl")   # 54 x 15.5 x 54, face avant en y = +11.2
bodies[1].export(f"{out}/dinbase.stl")      # 54 x 17 x 54, dos en y = -20.3
