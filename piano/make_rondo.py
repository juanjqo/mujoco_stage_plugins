#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 Juan Jose Quiroz Omana
#
# Makes rondo_alla_turca.h from the score of the Mutopia project, which is in the public domain (CC0), typeset by Rune Zedeler and
# Chris Sawer. It reads only what that score uses of the language of LilyPond.
#
#   python3 make_rondo.py KV331_3_RondoAllaTurcaNotes.ly > rondo_alla_turca.h
#
# https://github.com/MutopiaProject/MutopiaProject/tree/master/ftp/MozartWA/KV331/KV331_3_RondoAllaTurca

import re
import sys

STEPS = {"c": 0, "d": 2, "e": 4, "f": 5, "g": 7, "a": 9, "h": 11}
LETTERS = "cdefgah"
TOKEN = re.compile(r"""\s*(?:(?P<command>\\[a-zA-Z]+|\\\\)
    |(?P<note>[a-hrs](?:is)?(?![a-z])[',]*!?)(?P<duration>\d+\.?(?:\*\d+/\d+)?)?
    |(?P<open><<|<(?!<))|(?P<close>>>|>[',]*(?P<chord_duration>\d+\.?)?)
    |(?P<mark>\^\\tenuto|[-^](?:\\[a-z]+|[-.>\d])|[][|()])
    |(?P<brace>[{}])|unfold|(?P<number>\d+))""", re.X)


def read(text):
    """The variables of the score, each one with its tokens"""
    text = re.sub(r"%.*", "", text)
    variables = {}
    for match in re.finditer(r"^(\w+) = ((?:\\\w+ [a-g][',]*(?: [a-g][',]*)? )?)\{", text, re.M):
        depth, end = 1, match.end()
        while depth:
            depth += {"{": 1, "}": -1}.get(text[end], 0)
            end += 1
        variables[match[1]] = (match[2].split(), text[match.end():end - 1])
    return variables


def tokens(text):
    at, found = 0, []
    text = text.rstrip()
    while at < len(text):
        match = TOKEN.match(text, at)
        if not match:
            raise ValueError("What is this? " + text[at:at + 40])
        found.append(match)
        at = match.end()
    return found


def octaves(name):
    return name.count("'") - name.count(",")


class Voice:
    """Reads a voice, and keeps its notes: [start, beats, key, is in a chord, has an accent]"""

    def __init__(self, variables):
        self.variables = variables
        self.notes = []
        self.time = 0
        self.beats = 1  # of the last duration
        self.last = []  # the last notes, for what is written after them
        self.previous = None  # (octave, letter) for \relative

    def key(self, name):
        letter = name[0]
        octave = octaves(name)
        if self.previous is not None:  # the nearest one to the previous note
            steps = LETTERS.index(letter) - self.previous[1]
            octave += self.previous[0] + (1 if steps < -3 else -1 if steps > 3 else 0)
            self.previous = (octave, LETTERS.index(letter))
        return 48 + 12 * octave + STEPS[letter] + ("is" in name)

    def duration(self, text):
        if text:
            number, _, factor = text.partition("*")
            self.beats = 4 / int(number.rstrip(".")) * (1.5 if number.endswith(".") else 1)
            self.next_beats = self.beats * (eval_fraction(factor) if factor else 1)
        else:
            self.next_beats = self.beats
        return self.next_beats

    def add(self, keys, beats):
        self.last = [[self.time, beats, key, len(keys) > 1, False] for key in keys]
        self.notes += self.last
        self.time += beats

    def play(self, name):
        header, body = self.variables[name]
        first = len(self.notes)
        before = self.previous
        self.previous = None
        shift = 0
        if header and header[0] == "\\relative":
            self.previous = (octaves(header[1]), 0)
        elif header:
            shift = 12 * (octaves(header[2]) - octaves(header[1]))
        self.run(tokens(body))
        for note in self.notes[first:]:
            note[2] += shift
        self.previous = before

    def group(self, found, i):
        """The tokens inside the braces that open at i, and where they end"""
        depth, end = 1, i + 1
        while depth:
            depth += {"{": 1, "}": -1}.get(found[end]["brace"], 0)
            end += 1
        return found[i + 1:end - 1], end

    def run(self, found):
        i = 0
        while i < len(found):
            token = found[i]
            i += 1
            command = token["command"]
            if command == "\\grace":
                i = self.grace(found, i)
            elif command == "\\repeat":  # unfold n { }
                times = int(found[i + 1]["number"])
                inside, i = self.group(found, i + 2)
                for _ in range(times):
                    self.run(inside)
            elif command == "\\trill" or (token["mark"] or "").endswith("\\trill"):
                self.trill()
            elif command == "\\accent" or token["mark"] == "->":
                self.accent()
            elif command and command[1:] in self.variables:
                self.play(command[1:])
            elif token["note"]:
                beats = self.duration(token["duration"])
                if token["note"][0] in "rs":
                    self.time += beats
                else:
                    self.add([self.key(token["note"])], beats)
            elif token["open"] == "<<":
                i = self.voices(found, i)
            elif token["open"] == "<":
                i = self.chord(found, i)
            elif token["mark"] == "-.":  # staccato
                for note in self.last:
                    note[1] *= 0.6
            elif command not in (None, "\\tenuto", "\\arpeggio"):
                raise ValueError(command)

    def accent(self):
        for note in self.last:
            note[4] = True

    def chord(self, found, i):
        keys, outside = [], self.previous
        while not found[i]["close"]:
            if found[i]["note"]:
                keys.append(self.key(found[i]["note"]))
                if len(keys) == 1:
                    first = self.previous
            i += 1
        if outside is not None:
            self.previous = first  # the next note is near the first one of the chord
        self.add(keys, self.duration(found[i]["chord_duration"]))
        return i + 1

    def voices(self, found, i):
        """<< a \\\\ b >>: both at the same time"""
        start, end = self.time, i
        while found[end]["close"] != ">>":
            if found[end]["open"] == "<<":
                raise ValueError("Voices inside voices")
            end += 1
        ends, part = [], []
        for token in found[i:end] + [None]:
            if token is None or token["command"] == "\\\\":
                self.time = start
                self.run([t for t in part if not t["brace"]])
                ends.append(self.time)
                part = []
            else:
                part.append(token)
        self.time = max(ends)
        return end + 1

    def grace(self, found, i):
        """Short notes just before the beat"""
        if found[i]["brace"]:
            inside, i = self.group(found, i)
        else:
            inside, i = [found[i]], i + 1
        inside = [t for t in inside if t["note"]]
        start, beats = self.time, self.beats
        self.time -= GRACE * len(inside)
        for token in inside:
            self.duration(token["duration"])
            self.add([self.key(token["note"])], GRACE)
        self.time = start
        return i

    def trill(self):
        start, beats, key, _, _ = self.last[0]
        self.notes.remove(self.last[0])
        self.time = start
        above = key + (1 if key % 12 in (4, 11) else 2)
        for k in range(round(beats / TRILL)):
            self.add([key if k % 2 else above], TRILL)


GRACE = 0.125
TRILL = 0.125


def eval_fraction(text):
    top, bottom = text.split("/")
    return int(top) / int(bottom)


def section(variables, right, left, strength):
    notes, lengths = [], []
    for names, is_right in ((right, True), (left, False)):
        voice = Voice(variables)
        for name in names:
            voice.play(name)
        lengths.append(voice.time)
        for start, beats, key, in_chord, accent in voice.notes:
            part = "M" if is_right else "C" if in_chord else "B"
            loud = strength * (1 if is_right else 0.75) + (0.15 if accent else 0)
            notes.append([start, beats, key, loud, part])
    if abs(lengths[0] - lengths[1]) > 1e-9:
        raise ValueError(f"The hands do not end together: {right} {lengths}")
    # A key that both hands want is of the first one that is written, and a key goes up before it is struck again
    clean = {}
    for note in notes:
        clean.setdefault((round(note[0], 4), note[2]), note)
    notes = sorted(clean.values(), key=lambda n: (n[0], n[2]))
    for k, note in enumerate(notes):
        for later in notes[k + 1:]:
            if later[2] == note[2]:
                note[1] = min(note[1], later[0] - note[0])
                break
    return notes, lengths[0]


def main():
    variables = read(open(sys.argv[1], encoding="utf-8").read())
    variables.pop("dynamics", None)
    variables["leftend"] = ([], r"a,4")
    variables["leftturn"] = ([], r"\stra a8-. a8-.")
    sections = {
        "A": section(variables, ["righta"], ["lefta"], 0.55),
        "B": section(variables, ["rightb", "rightaa"], ["leftb", "leftaa"], 0.55),
        "C": section(variables, ["rightc"], ["leftc", "leftend"], 0.75),
        "D": section(variables, ["rightd"], ["leftd"], 0.5),
        "E": section(variables, ["righte"], ["lefte"], 0.5),
        "BROKEN": section(variables, ["rightco", "rightcoa"], ["leftc", "leftend"], 0.75),
        "CODA": section(variables, ["rightcoat", "rightf"], ["leftturn", "leftf"], 0.75),
    }
    print("""/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

// Made by make_rondo.py, do not edit it. The notes are those of the score of the Mutopia project, typeset by Rune Zedeler and Chris
// Sawer, which is in the public domain (CC0): https://www.mutopiaproject.org

#pragma once
#include <vector>
#include "song.h"

namespace rondo_alla_turca
{
// A part of the piece, without its repetitions
struct Section
{
    double beats;
    std::vector<Note> notes;  // the key, when, how long, how strong and who plays it
};

constexpr Part M = Part::MELODY, C = Part::CHORDS, B = Part::BASS;
""")
    for name, (notes, beats) in sections.items():
        print(f"inline const Section {name}_SECTION = {{{beats:g}, {{")
        line = "   "
        for start, length, key, loud, part in notes:
            item = f" {{{key}, {round(start, 4):g}, {round(length, 4):g}, {round(loud, 2):g}, {part}}},"
            if len(line + item) > 130:
                print(line)
                line = "   "
            line += item
        print(line + "\n}};\n")
    print("}  // namespace rondo_alla_turca")


if __name__ == "__main__":
    main()
