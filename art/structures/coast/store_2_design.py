"""The coastal town's store, restyled by tools/m25_coast.py (store_2.png): its outline, collision
and depth those of the store (coast/store_design.py)."""
import os, runpy


def design():
    return runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'store_design.py'))['design']()
