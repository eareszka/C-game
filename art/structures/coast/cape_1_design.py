"""The coastal town's cape, restyled by tools/m25_coast.py (cape_1.png): its outline, collision
and depth those of the cape (coast/cape_design.py)."""
import os, runpy


def design():
    return runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'cape_design.py'))['design']()
