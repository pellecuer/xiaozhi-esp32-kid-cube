"""Starts xiaozhi-server with the CubeKid greffon installed. Run from the server folder."""

import os
import runpy
import sys

sys.path.insert(0, os.getcwd())
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import cubekid_plugin  # noqa: E402

cubekid_plugin.install()
runpy.run_path("app.py", run_name="__main__")
