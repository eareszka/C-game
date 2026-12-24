"""A coastal captain as the first house: its roof and raised porch (tools/gable.py, tools/porch.py),
drawn by tools/m25_coast.py (captain_3.png); the collision and depth those of town 0's porch houses."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
import gable, porch

NAME, PORCH, BASE, W = 'captain_3', (6, 117, 159, 16, 128), 95, 144


def design():
    porch.PORCH[NAME], gable.GABLE[NAME] = PORCH, BASE
    d = {'view_w': W, 'order': ['house'], 'views': {}, 'pal': {}, 'door': [PORCH[3] // 16, PORCH[2] // 16, 1]}
    return porch.raise_design(NAME, gable.ground(NAME, d))
