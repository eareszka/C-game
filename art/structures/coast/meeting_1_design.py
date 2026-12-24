"""The coastal town's meeting, restyled by tools/m25_coast.py (meeting_1.png): its outline, collision
and depth those of the meeting (coast/meeting_design.py)."""
import os, runpy


def design():
    return runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'meeting_design.py'))['design']()
