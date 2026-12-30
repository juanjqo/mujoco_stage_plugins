#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Juan Jose Quiroz Omana
#
# Makes fur_elise.h from the score of the Mutopia project, which Stelios Samelis typeset and put in the public domain. It reads only what
# that score uses of the language of LilyPond.
#
#   python3 make_fur_elise.py fur_Elise_WoO59.ly > fur_elise.h
#
# https://www.mutopiaproject.org/cgibin/piece-info.cgi?id=931

import re
import sys
from fractions import Fraction

STEPS = {"c": 0, "d": 2, "e": 4, "f": 5, "g": 7, "a": 9, "b": 11}
NOTE = r"[a-g](?:isis|eses|is|es)?[',]*!?"
TOKEN = re.compile(rf"""\\(?P<command>[a-zA-Z]+)|(?P<chord><[^<>]+>)(?P<chord_duration>\d+\.*)?
    |(?P<note>{NOTE})(?P<duration>\d+\.*)?(?![a-zA-Z])|(?P<rest>[rRs])(?P<rest_duration>\d+\.*)?(?![a-zA-Z])
    |(?P<brace>[{{}}])|(?P<number>\d+(?:/\d+)?)""", re.X)
IGNORED = [r"%.*", r"\\markup \{[^{}]*(?:\{[^{}]*\}[^{}]*)*\}", r'"[^"]*"', r"\\set [\w.]+ = (?:#\([^()]*\)|)", r"\\override \S+ = \S+", r"\\tempo \d+ = \d+",
           r"\\(?:clef|key) \w+(?: \\minor)?", r"\\time \d+/\d+", r"\\partial \d+", r"\\ottava #\d+", r"\\tupletSpan \d+"]
GRACE = Fraction(1, 12)


def key_of(name):
    accidental = 2 * name.count("isis") or name.count("is") or -(2 * name.count("eses") or name[1:].count("es"))
    return 48 + STEPS[name[0]] + accidental + 12 * (name.count("'") - name.count(","))


class Staff:
    """Reads a staff, and keeps its notes: [start, beats, key, is in a chord]"""

    def __init__(self, text):
        for pattern in IGNORED:
            text = re.sub(pattern, " ", text)
        self.tokens = list(TOKEN.finditer(text))
        self.notes, self.pedals = [], []
        self.time, self.beats, self.scale = Fraction(0), Fraction(1), Fraction(1)
        self.last = self.start = self.delay = Fraction(0)  # when the last note starts, for the pedal, and how much the next one waits
        self.run(0, len(self.tokens))

    def group(self, i):
        """Where the braces that open at i end"""
        depth = 0
        while True:
            depth += {"{": 1, "}": -1}.get(self.tokens[i]["brace"], 0)
            i += 1
            if depth == 0:
                return i

    def duration(self, text):
        if text:
            number = text.rstrip(".")
            self.beats = Fraction(4, int(number)) * (Fraction(3, 2) if text.endswith(".") else 1)
        return self.beats * self.scale

    def run(self, i, end):
        while i < end:
            token = self.tokens[i]
            command = token["command"]
            if command == "repeat":
                i = self.repeat(i)
                continue
            if command == "tuplet":
                stop = self.group(i + 2)
                self.scale = 1 / Fraction(self.tokens[i + 1]["number"])
                self.run(i + 3, stop - 1)
                self.scale = Fraction(1)
                i = stop
                continue
            if command in ("grace", "appoggiatura"):
                i = self.grace(i + 1)
                continue
            if command == "sustainOn":  # it is written after its note, and it is for its beginning
                self.pedals.append([self.last, None])
            elif command == "sustainOff" and self.pedals and self.pedals[-1][1] is None:
                self.pedals[-1][1] = self.last
            self.last = self.time
            if token["note"]:
                self.add([token["note"]], self.duration(token["duration"]))
            elif token["chord"]:
                self.add(re.findall(NOTE, token["chord"]), self.duration(token["chord_duration"]))
            elif token["rest"]:
                self.time += self.duration(token["rest_duration"])
            else:
                self.last = self.last if token["brace"] else self.start
            self.start = self.last
            i += 1

    def add(self, names, beats):
        self.notes += [[self.time + self.delay, beats - self.delay, key_of(name), len(names) > 1] for name in names]
        self.time += beats
        self.delay = 0

    def repeat(self, i):
        """repeat volta 2 { } alternative { { } { } }, or repeat unfold n { }"""
        times = int(next(t for t in self.tokens[i + 1:] if t["number"])["number"])
        first = next(k for k in range(i, len(self.tokens)) if self.tokens[k]["brace"])
        end = self.group(first)
        endings, after = [], end
        if end < len(self.tokens) and self.tokens[end]["command"] == "alternative":
            after = self.group(end + 1)
            at = end + 2
            while at < after - 1:
                stop = self.group(at)
                endings.append((at + 1, stop - 1))
                at = stop
        for k in range(times):
            self.run(first + 1, end - 1)
            if endings:
                self.run(*endings[k])
        return after

    def grace(self, i):
        """Short notes: one goes just before the beat, and several ones on the beat, so the next note waits for them"""
        end = self.group(i) if self.tokens[i]["brace"] else i + 1
        names = [t["note"] for t in self.tokens[i:end] if t["note"]]
        is_before = len(names) == 1
        start = self.time - (GRACE if is_before else 0)
        self.notes += [[start + GRACE * k, GRACE, key_of(name), False] for k, name in enumerate(names)]
        self.delay = 0 if is_before else GRACE * len(names)
        return end


def staff_of(text, name):
    start = text.index("{", text.index(f'"{name}"'))
    depth, end = 0, start
    while True:
        depth += {"{": 1, "}": -1}.get(text[end], 0)
        end += 1
        if depth == 0:
            return Staff(text[start + 1:end - 1])


def main():
    text = open(sys.argv[1], encoding="utf-8").read()
    up, down, pedal = (staff_of(text, name) for name in ("up", "down", "pedalOne"))
    if up.time != down.time:
        raise ValueError(f"The hands do not end together: {up.time} {down.time}")
    clean = {}  # a key that both hands want is of the right one
    for staff, is_right in ((up, True), (down, False)):
        for start, beats, key, in_chord in staff.notes:
            clean.setdefault((start, key), [start, beats, key, "M" if is_right else "C" if in_chord else "B"])
    notes = sorted(clean.values(), key=lambda n: (n[0], n[2]))
    for k, note in enumerate(notes):  # it goes up before it is struck again
        for later in notes[k + 1:]:
            if later[2] == note[2]:
                note[1] = min(note[1], later[0] - note[0])
                break
    print("""/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

// Made by make_fur_elise.py, do not edit it. The notes and the pedal are those of the score of the Mutopia project, typeset by Stelios
// Samelis, which is in the public domain: https://www.mutopiaproject.org

#pragma once
#include <utility>
#include <vector>

namespace fur_elise_score
{
struct Written
{
    int key;
    double start, beats;
    char part;  // M: the right hand, C: a chord of the left one, B: another note of the left one
};
""")
    print(f"constexpr double BEATS = {float(up.time):g};  // with the repetitions\n")

    def table(kind, name, items):
        print(f"inline const std::vector<{kind}> {name} = {{")
        line = "   "
        for item in items:
            if len(line + item) > 130:
                print(line)
                line = "   "
            line += item
        print(line + "\n};\n")

    table("Written", "NOTES", [f" {{{n[2]}, {round(float(n[0]), 4):g}, {round(float(n[1]), 4):g}, '{n[3]}'}}," for n in notes])
    table("std::pair<double, double>", "PEDALS", [f" {{{float(a):g}, {float(b):g}}}," for a, b in pedal.pedals])
    print("}  // namespace fur_elise_score")
    print(f"{len(notes)} notes, {float(up.time)} beats, the pedal ends at {float(pedal.time)}", file=sys.stderr)


if __name__ == "__main__":
    main()
