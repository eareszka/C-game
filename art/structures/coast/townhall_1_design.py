"""The coastal town's townhall, restyled by tools/m25_coast.py (townhall_1.png): its outline, collision
and depth those of the townhall (coast/townhall_design.py)."""
import os, runpy


def design():
    return runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'townhall_design.py'))['design']()
