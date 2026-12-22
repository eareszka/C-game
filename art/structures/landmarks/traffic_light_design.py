"""The traffic_light landmark (wasteland): drawn in lm_set.py, this is what gen_entrance_art.py reads."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lm_set import design_for
from landmark_shapes import main


def design():
    return design_for('traffic_light')


if __name__ == '__main__':
    main(design)
