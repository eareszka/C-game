"""The coastal town's inn, restyled by tools/m25_coast.py (inn_3.png): its outline, collision
and depth those of the inn (coast/inn_design.py)."""
import os, runpy


def design():
    return runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'inn_design.py'))['design']()
