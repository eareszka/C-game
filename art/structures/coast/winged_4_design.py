"""The coastal town's winged, restyled by tools/m25_coast.py (winged_4.png): its outline, collision
and depth those of the winged (coast/winged_design.py)."""
import os, runpy


def design():
    return runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'winged_design.py'))['design']()
