#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Juan Jose Quiroz Omana, https://github.com/juanjqo/mujoco_stage_plugins
"""Writes piano.xml, a piano with keys that move:

    python3 make_piano.py                        # a whole piano, from A0 to C8: 88 keys
    python3 make_piano.py --first 48 --keys 25   # two octaves, from C3 to C5
"""
import argparse
from pathlib import Path

PITCH = 0.0235                   # from a white key to the next one
GAP = 0.001                      # between two keys
BLACK_WIDTH = 0.0125
HINGE_Y, HINGE_Z = 0.05, 0.055   # the hinges are inside the case, behind the keys that are seen
FRONT = -0.15                    # where the white keys end
BLACK_FRONT = -0.095
CHEEK = 0.025                    # width of the sides of the case
BLACK_NOTES = (1, 3, 6, 8, 10)   # of the 12 of an octave


def is_black(note):
    return note % 12 in BLACK_NOTES


def box(low, high, material, extra=""):
    center = " ".join(f"{round((a + b) / 2, 6):.5g}" for a, b in zip(low, high))
    half = " ".join(f"{(b - a) / 2:.5g}" for a, b in zip(low, high))
    return f'<geom pos="{center}" size="{half}" material="{material}"{extra}/>'


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--first", type=int, default=21, help="MIDI number of the first note: 60 is the middle C")
    parser.add_argument("--keys", type=int, default=88)
    parser.add_argument("--output", type=Path, default=Path(__file__).with_name("piano.xml"))
    options = parser.parse_args()
    notes = range(options.first, options.first + options.keys)
    if not 0 <= notes[0] <= notes[-1] <= 127 or is_black(notes[0]) or is_black(notes[-1]):
        parser.error("The first and the last keys must be white, with numbers from 0 to 127")

    # The limits of each key along x. A black key is over the line between two white ones
    width = PITCH * sum(not is_black(note) for note in notes)
    sides, x = {}, -width / 2
    for note in notes:
        if is_black(note):
            sides[note] = (x - BLACK_WIDTH / 2, x + BLACK_WIDTH / 2)
        else:
            sides[note] = (x + GAP / 2, x + PITCH - GAP / 2)
            x += PITCH

    keys = []
    for note, (left, right) in sides.items():
        center = (left + right) / 2
        half = (right - left) / 2
        if is_black(note):
            geoms = [box((-half, BLACK_FRONT - HINGE_Y, -0.01), (half, 0, 0.021), "black_key")]
        else:
            # The black keys are in two notches of the white ones
            back_left = sides[note - 1][1] + GAP if note - 1 in sides and is_black(note - 1) else left
            back_right = sides[note + 1][0] - GAP if note + 1 in sides and is_black(note + 1) else right
            notch = BLACK_FRONT - GAP - HINGE_Y
            geoms = [box((-half, FRONT - HINGE_Y, -0.01), (half, notch, 0.01), "white_key"),
                     box((back_left - center, notch, -0.01), (back_right - center, 0, 0.01), "white_key")]
        keys.append(f'''      <body name="key_{note}" pos="{round(center, 6):.5g} {HINGE_Y} {HINGE_Z}" childclass="key" gravcomp="1">
        <joint name="key_{note}"/>
        <inertial pos="0 {-0.1 if not is_black(note) else -0.07} 0" mass="0.05" diaginertia="2e-4 1e-5 2e-4"/>
        ''' + "\n        ".join(geoms) + "\n      </body>")

    side = width / 2 + GAP
    case = [box((-side - CHEEK, FRONT - 0.01, 0), (side + CHEEK, 0.09, 0.03), "case"),
            box((-side - CHEEK, 0, 0.03), (side + CHEEK, 0.09, 0.11), "case"),
            box((-side - CHEEK, FRONT - 0.01, 0.03), (-side, 0, 0.075), "case"),
            box((side, FRONT - 0.01, 0.03), (side + CHEEK, 0, 0.075), "case"),
            box((-side, -0.002, 0.066), (side, 0, 0.082), "felt")]

    options.output.write_text(f'''<!-- A piano with {options.keys} keys. Each one is a body and a joint, key_<MIDI number>: key_60 is the middle C. A joint goes from 0 to 0.05 rad (pressed) -->
<!-- Written by make_piano.py. SPDX-License-Identifier: LGPL-3.0-or-later. Copyright (C) 2026 Juan Jose Quiroz Omana, https://github.com/juanjqo/mujoco_stage_plugins -->
<mujoco model="piano">
  <compiler angle="radian"/>

  <default>
    <!-- The keys do not collide with each other nor with the case, but they do with anything else -->
    <geom type="box" contype="1" conaffinity="0"/>
    <default class="key">
      <!-- The spring holds the key up: 0.3 N at its front to start moving it, and 0.55 N at the bottom -->
      <joint type="hinge" axis="1 0 0" range="0 0.05" stiffness="1" springref="-0.06" damping="0.02" armature="0.0005" solreflimit="0.005 1"/>
    </default>
  </default>

  <asset>
    <material name="case" rgba="0.05 0.05 0.06 1" specular="0.7" shininess="0.8" reflectance="0.05"/>
    <material name="white_key" rgba="0.95 0.94 0.90 1" specular="0.5" shininess="0.6"/>
    <material name="black_key" rgba="0.03 0.03 0.03 1" specular="0.6" shininess="0.7"/>
    <material name="felt" rgba="0.55 0.05 0.08 1" specular="0" shininess="0"/>
  </asset>

  <worldbody>
    <body name="piano">
      {(chr(10) + "      ").join(case)}
''' + "\n".join(keys) + '''
    </body>
  </worldbody>
</mujoco>
''')


if __name__ == "__main__":
    main()
