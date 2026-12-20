"""Copies cubekid_reseau.h into the sketches that use it (Arduino compiles only the sketch folder)."""

import pathlib
import shutil

here = pathlib.Path(__file__).resolve().parent
for sketch in ("appel_papa", "messages_famille", "boite_a_jeux"):
    shutil.copy(here / "cubekid_reseau.h", here.parent / sketch / "cubekid_reseau.h")
    print(f"copied into {sketch}/")
