"""The coastal town's shack, restyled by tools/m25_coast.py (shack_1.png): its outline, collision
and depth those of the shack (coast/shack_design.py)."""
import os, runpy


def design():
    return runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'shack_design.py'))['design']()
