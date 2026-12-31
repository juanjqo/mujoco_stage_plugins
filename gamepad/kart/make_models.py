#!/usr/bin/env python3
"""
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

Makes the files of the folder models: the shapes of the capybara and its kart, the circuit, and the scene.

    python3 make_models.py

It needs numpy, scipy and Pillow. The programs do not need it: run it only to change something, e.g., POINTS, which are those of the circuit.
"""

import os
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.interpolate import CubicSpline

FOLDER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "models")


# ----------------------------------------------------------------------------------------------------------------------
# Round shapes, from signed distances: negative inside
# ----------------------------------------------------------------------------------------------------------------------
def ellipsoid(p, center, radii):
    q = (p - np.array(center)) / np.array(radii)
    k0 = np.linalg.norm(q, axis=-1)
    k1 = np.linalg.norm(q / np.array(radii), axis=-1)
    return k0 * (k0 - 1) / np.maximum(k1, 1e-9)


def box(p, center, half, rounding, pitch=0.0):
    """pitch: around y, in degrees, up is positive"""
    q = p - np.array(center)
    c, s = np.cos(np.radians(pitch)), np.sin(np.radians(pitch))
    q = np.stack([c * q[..., 0] + s * q[..., 2], q[..., 1], -s * q[..., 0] + c * q[..., 2]], axis=-1)
    d = np.abs(q) - (np.array(half) - rounding)
    return np.linalg.norm(np.maximum(d, 0), axis=-1) + np.minimum(d.max(axis=-1), 0) - rounding


def capsule(p, a, b, ra, rb=None):
    rb = ra if rb is None else rb
    a, b = np.array(a, float), np.array(b, float)
    t = np.clip(((p - a) @ (b - a)) / ((b - a) @ (b - a)), 0, 1)
    return np.linalg.norm(p - a - t[..., None] * (b - a), axis=-1) - (ra + t * (rb - ra))


def union(*shapes, k=0.0):
    """k: how much they melt together"""
    d = shapes[0]
    for other in shapes[1:]:
        if k > 0:
            h = np.clip(0.5 + 0.5 * (other - d) / k, 0, 1)
            d = other + h * (d - other) - k * h * (1 - h)
        else:
            d = np.minimum(d, other)
    return d


def cut(a, b, k=0.02):
    return -union(-a, b, k=k)


def both(function):
    """The same shape at each side"""
    return lambda p: np.minimum(function(p), function(p * np.array([1, -1, 1])))


def surface(sdf, low, high, step):
    """The surface of a signed distance, with surface nets"""
    axes = [np.arange(a, b + step, step) for a, b in zip(low, high)]
    grid = np.stack(np.meshgrid(*axes, indexing="ij"), axis=-1)
    value = sdf(grid)
    n = np.array(value.shape)
    corners = [np.array(c) for c in np.ndindex(2, 2, 2)]
    at = lambda c: value[c[0]:n[0] - 1 + c[0], c[1]:n[1] - 1 + c[1], c[2]:n[2] - 1 + c[2]]
    total, count = np.zeros((*(n - 1), 3)), np.zeros(n - 1)
    for c in corners:
        for axis in range(3):
            if c[axis]:
                continue
            d = c.copy()
            d[axis] = 1
            va, vb = at(c), at(d)
            crossing = (va < 0) != (vb < 0)
            t = np.where(crossing, va / np.where(crossing, va - vb, 1), 0)
            point = np.broadcast_to(c.astype(float), total.shape).copy()
            point[..., axis] = t
            total += point * crossing[..., None]
            count += crossing
    used = count > 0
    index = -np.ones(n - 1, int)
    index[used] = np.arange(used.sum())
    cells = np.argwhere(used)
    vertices = np.array([a[0] for a in axes]) + step * (cells + total[used] / count[used][:, None])
    for _ in range(3):  # exactly on the surface
        e = 0.2 * step
        d = sdf(vertices)
        gradient = np.stack([(sdf(vertices + e * u) - sdf(vertices - e * u)) / (2 * e) for u in np.eye(3)], axis=-1)
        vertices -= 0.8 * d[:, None] * gradient / np.maximum((gradient ** 2).sum(-1, keepdims=True), 0.3)
    faces = []
    for axis in range(3):
        u, v = (axis + 1) % 3, (axis + 2) % 3
        a = np.take(value, range(n[axis] - 1), axis) < 0
        b = np.take(value, range(1, n[axis]), axis) < 0
        for sign in (True, False):
            for i in np.argwhere((a != b) & (a == sign)):
                if i[u] == 0 or i[v] == 0 or i[u] >= n[u] - 1 or i[v] >= n[v] - 1:
                    continue
                quad = []
                for du, dv in ((-1, -1), (0, -1), (0, 0), (-1, 0)):
                    j = i.copy()
                    j[u] += du
                    j[v] += dv
                    quad.append(index[tuple(j)])
                if not sign:
                    quad.reverse()
                faces += [quad[:3], [quad[0], quad[2], quad[3]]]
    return vertices, np.array(faces)


# ----------------------------------------------------------------------------------------------------------------------
# Shapes made of points
# ----------------------------------------------------------------------------------------------------------------------
def lathe(profile, sides, tread=0.0):
    """Turns (radius, y) points around the y axis. tread: how deep the grooves of the outer points are"""
    profile = np.array(profile, float)
    outer = profile[:, 0].max()
    vertices, faces, n = [], [], len(profile)
    for s in range(sides):
        angle = 2 * np.pi * s / sides
        for r, y in profile:
            if tread and r > 0.93 * outer and s % 3 == 0:
                r -= tread
            vertices.append((r * np.cos(angle), y, -r * np.sin(angle)))
        for i in range(n):
            a, b = s * n + i, s * n + (i + 1) % n
            c, d = ((s + 1) % sides) * n + i, ((s + 1) % sides) * n + (i + 1) % n
            faces += [(a, b, c), (b, d, c)]
    return np.array(vertices), np.array(faces)


def ribbon(center, normal, left, right, top, bottom, ranges=None):
    """A strip along the circuit, from left to right (m from its center), closed below. ranges: [from, to) of its samples"""
    n = len(center)
    vertices, faces = [], []
    if ranges is None:
        ranges = [(0, n)]
    for start, end in ranges:
        base, closed = len(vertices), end - start == n
        count = end - start + (0 if closed else 1)
        for i in range(start, start + count):
            c, s = center[i % n], normal[i % n]
            for side, z in ((left, bottom), (left, top), (right, top), (right, bottom)):
                vertices.append((*(c + side * s), z))
        for i in range(count if closed else count - 1):
            for k in range(4):
                a, b = base + 4 * i + k, base + 4 * i + (k + 1) % 4
                c, d = base + 4 * ((i + 1) % count) + k, base + 4 * ((i + 1) % count) + (k + 1) % 4
                faces += [(a, b, c), (b, d, c)]
        if not closed:
            last = base + 4 * (count - 1)
            faces += [(base, base + 2, base + 1), (base, base + 3, base + 2), (last, last + 1, last + 2), (last, last + 2, last + 3)]
    return np.array(vertices), np.array(faces)


def write(name, shape, texture=0.0):
    """texture: the size of its image, in m, seen from above"""
    vertices, faces = shape
    a, b, c = (vertices[faces[:, k]] for k in range(3))
    if np.einsum("ij,ij->i", a, np.cross(b, c)).sum() < 0:
        faces = faces[:, ::-1]
    with open(os.path.join(FOLDER, name + ".obj"), "w") as file:
        file.write("# Made by make_models.py\n")
        file.writelines("v %.5g %.5g %.5g\n" % tuple(v) for v in vertices)
        if texture:
            file.writelines("vt %.4f %.4f\n" % tuple(v[:2] / texture) for v in vertices)
            file.writelines("f %d/%d %d/%d %d/%d\n" % tuple(np.repeat(f + 1, 2)) for f in faces)
        else:
            file.writelines("f %d %d %d\n" % tuple(f + 1) for f in faces)
    print("%-14s %6d triangles" % (name, len(faces)))


# ----------------------------------------------------------------------------------------------------------------------
# The kart: x forwards, y to the left, and the ground at z = 0
# ----------------------------------------------------------------------------------------------------------------------
def make_kart():
    def paint(p):
        nose = union(box(p, (0.62, 0, 0.24), (0.36, 0.23, 0.10), 0.09, pitch=-9), ellipsoid(p, (0.92, 0, 0.2), (0.14, 0.27, 0.09)), k=0.1)
        fairing = box(p, (0.42, 0, 0.40), (0.10, 0.20, 0.10), 0.07, pitch=-35)
        side = both(lambda q: box(q, (0.02, 0.37, 0.22), (0.34, 0.12, 0.11), 0.09))(p)
        floor = box(p, (0.0, 0, 0.13), (0.72, 0.30, 0.05), 0.04)
        back = box(p, (-0.56, 0, 0.30), (0.16, 0.26, 0.16), 0.09)
        d = union(union(nose, fairing, k=0.08), side, floor, back, k=0.05)
        return cut(d, box(p, (-0.08, 0, 0.42), (0.36, 0.23, 0.24), 0.08), k=0.03)

    write("kart_paint", surface(paint, (-0.85, -0.6, 0.0), (1.15, 0.6, 0.65), 0.024))

    def dark(p):
        seat = cut(box(p, (-0.36, 0, 0.44), (0.09, 0.25, 0.27), 0.08, pitch=14), ellipsoid(p, (-0.22, 0, 0.52), (0.16, 0.2, 0.3)))
        front = union(capsule(p, (1.06, -0.34, 0.17), (1.06, 0.34, 0.17), 0.035),
                      both(lambda q: capsule(q, (1.06, 0.34, 0.17), (0.75, 0.3, 0.15), 0.03))(p), k=0.03)
        rear = union(capsule(p, (-0.84, -0.42, 0.24), (-0.84, 0.42, 0.24), 0.035),
                     both(lambda q: capsule(q, (-0.84, 0.3, 0.24), (-0.6, 0.25, 0.2), 0.03))(p), k=0.03)
        axles = union(capsule(p, (0.6, -0.42, 0.17), (0.6, 0.42, 0.17), 0.03), capsule(p, (-0.55, -0.45, 0.21), (-0.55, 0.45, 0.21), 0.035))
        column = capsule(p, (0.42, 0, 0.42), (0.27, 0, 0.56), 0.02)
        return union(seat, front, rear, axles, column)

    write("kart_dark", surface(dark, (-0.92, -0.55, 0.05), (1.14, 0.55, 0.8), 0.02))

    def metal(p):
        engine = union(box(p, (-0.62, 0, 0.50), (0.085, 0.12, 0.09), 0.02), *[box(p, (-0.62, 0, 0.45 + 0.05 * i), (0.115, 0.15, 0.014), 0.012) for i in range(4)])
        end = np.array([-0.88, 0, 0.35]) / np.hypot(0.88, 0.35)
        pipes = both(lambda q: np.maximum(union(capsule(q, (-0.62, 0.17, 0.44), (-0.76, 0.19, 0.42), 0.035), capsule(q, (-0.76, 0.19, 0.42), (-1.04, 0.19, 0.531), 0.035, 0.055), k=0.02),
                                          (q - np.array([-1.0, 0.19, 0.515])) @ end))(p)
        return union(engine, pipes)

    write("kart_metal", surface(metal, (-1.06, -0.3, 0.33), (-0.45, 0.3, 0.66), 0.0105))

    def wheel(p):  # around x
        r = np.hypot(p[..., 1], p[..., 2])
        ring = np.hypot(r - 0.115, p[..., 0]) - 0.02
        spokes = np.minimum(capsule(p, (0, -0.11, 0), (0, 0.11, 0), 0.013), capsule(p, (0, 0, -0.11), (0, 0, 0), 0.013))
        return union(ring, spokes, ellipsoid(p, (0, 0, 0), (0.018, 0.035, 0.035)), k=0.01)

    write("steering_wheel", surface(wheel, (-0.04, -0.15, -0.15), (0.04, 0.15, 0.15), 0.011))

    # Of radius and half width 1: the two sizes are scales
    tire = [(0.55, -0.8), (0.80, -1.0), (0.93, -0.92), (1.0, -0.65), (1.0, -0.12), (0.955, -0.08), (0.955, 0.08), (1.0, 0.12), (1.0, 0.65),
            (0.93, 0.92), (0.80, 1.0), (0.55, 0.8)]
    write("tire", lathe(tire, 48, tread=0.045))
    rim = [(0.02, -0.55), (0.18, -0.62), (0.22, -0.35), (0.42, -0.42), (0.56, -0.86), (0.60, -0.80), (0.60, 0.80), (0.56, 0.86), (0.42, 0.42), (0.22, 0.35),
           (0.18, 0.62), (0.02, 0.55)]
    write("rim", lathe(rim, 24))


# ----------------------------------------------------------------------------------------------------------------------
# The capybara
# ----------------------------------------------------------------------------------------------------------------------
def head(p):
    """With its neck at the origin. Long, and as high at the snout as at the eyes"""
    skull = box(p, (0.02, 0, 0.195), (0.16, 0.125, 0.12), 0.10, pitch=3)
    snout = box(p, (0.19, 0, 0.165), (0.15, 0.108, 0.122), 0.07, pitch=-3)
    lips = both(lambda q: ellipsoid(q, (0.255, 0.055, 0.085), (0.09, 0.062, 0.058)))(p)
    cheeks = both(lambda q: ellipsoid(q, (0.08, 0.075, 0.12), (0.15, 0.08, 0.095)))(p)
    neck = capsule(p, (-0.06, 0, -0.10), (-0.01, 0, 0.10), 0.18, 0.14)
    brows = both(lambda q: ellipsoid(q, (0.09, 0.098, 0.275), (0.05, 0.035, 0.026)))(p)
    ears = both(lambda q: cut(ellipsoid(q, (-0.10, 0.098, 0.315), (0.026, 0.036, 0.042)), ellipsoid(q, (-0.078, 0.112, 0.325), (0.02, 0.02, 0.027)), k=0.008))(p)
    nostrils = both(lambda q: ellipsoid(q, (0.338, 0.05, 0.215), (0.02, 0.018, 0.012)))(p)
    return cut(union(union(skull, snout, lips, cheeks, neck, brows, k=0.05), ears, k=0.015), nostrils, k=0.01)


def make_capybara():
    write("capybara_head", surface(head, (-0.28, -0.24, -0.30), (0.40, 0.24, 0.40), 0.0155))
    # The front of the snout, darker, over the head
    nose = lambda p: np.maximum(head(p) - 0.004, ellipsoid(p, (0.34, 0, 0.222), (0.065, 0.09, 0.06)))
    write("capybara_head_far", surface(head, (-0.28, -0.24, -0.30), (0.40, 0.24, 0.40), 0.032))  # of the public
    write("capybara_nose", surface(nose, (0.24, -0.12, 0.12), (0.40, 0.12, 0.31), 0.010))

    def torso(p):  # sitting in the kart, with its hip at the origin
        body = union(ellipsoid(p, (0.0, 0, 0.16), (0.21, 0.225, 0.24)), ellipsoid(p, (-0.02, 0, 0.36), (0.17, 0.19, 0.22)), k=0.1)
        arms = both(lambda q: union(capsule(q, (0.0, 0.17, 0.42), (0.22, 0.235, 0.29), 0.075, 0.055), capsule(q, (0.22, 0.235, 0.29), (0.44, 0.125, 0.335), 0.055, 0.042), k=0.03))(p)
        legs = both(lambda q: union(ellipsoid(q, (0.16, 0.13, 0.05), (0.2, 0.095, 0.095)), capsule(q, (0.28, 0.13, 0.05), (0.52, 0.12, -0.02), 0.06, 0.05), k=0.05))(p)
        return union(body, arms, legs, k=0.05)

    write("capybara_torso", surface(torso, (-0.28, -0.34, -0.14), (0.62, 0.34, 0.62), 0.0205))

    def loaf(p):  # one that rests, on the ground
        body = union(ellipsoid(p, (-0.12, 0, 0.26), (0.46, 0.25, 0.26)), ellipsoid(p, (-0.36, 0, 0.27), (0.24, 0.255, 0.265)), k=0.12)
        neck = capsule(p, (0.18, 0, 0.32), (0.36, 0, 0.46), 0.19, 0.13)
        feet = both(lambda q: union(ellipsoid(q, (0.26, 0.13, 0.05), (0.11, 0.055, 0.05)), ellipsoid(q, (-0.30, 0.2, 0.06), (0.15, 0.07, 0.06))))(p)
        return union(union(body, neck, k=0.12), feet, k=0.03)

    write("capybara_loaf", surface(loaf, (-0.70, -0.34, -0.04), (0.58, 0.34, 0.68), 0.045))


# ----------------------------------------------------------------------------------------------------------------------
# The circuit
# ----------------------------------------------------------------------------------------------------------------------
POINTS = [(-20, -32), (-5, -32), (10, -32), (27, -31), (42, -24), (45, -9), (34, 0), (22, 7), (24, 21), (38, 28), (40, 41), (24, 47), (8, 40),
          (0, 26), (-10, 16), (-24, 20), (-32, 34), (-47, 36), (-55, 22), (-52, 2), (-46, -18), (-35, -29)]
HALF_WIDTH = 4.0
SAMPLE = 0.5  # m


def circuit():
    """Its center, the direction towards its left and its curvature (positive to the left), each SAMPLE. It starts at the line"""
    points = np.array(POINTS + POINTS[:1], float)
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(points, axis=0), axis=1))])
    for _ in range(4):  # so that the parameter is the length
        spline = CubicSpline(s, points, bc_type="periodic")
        fine = np.linspace(0, s[-1], 8001)
        length = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(spline(fine), axis=0), axis=1))])
        s = np.interp(s, fine, length)
    spline = CubicSpline(s, points, bc_type="periodic")
    n = int(round(s[-1] / SAMPLE))
    start = s[1]
    t = (start + np.arange(n) * s[-1] / n) % s[-1]
    d, dd = spline(t, 1), spline(t, 2)
    speed = np.linalg.norm(d, axis=1)
    left = np.stack([-d[:, 1], d[:, 0]], axis=1) / speed[:, None]
    return spline(t), left, (d[:, 0] * dd[:, 1] - d[:, 1] * dd[:, 0]) / speed ** 3


def runs(flags):
    """[from, to) of each run of a closed list"""
    n = len(flags)
    if flags.all():
        return [(0, n)]
    first = next(i for i in range(n) if not flags[i])
    result, begin = [], None
    for i in range(first, first + n + 1):
        on = flags[i % n]
        if on and begin is None:
            begin = i
        if not on and begin is not None:
            result.append((begin, i))
            begin = None
    return result


def make_circuit():
    center, left, curvature = circuit()
    n = len(center)
    write("road", ribbon(center, left, HALF_WIDTH, -HALF_WIDTH, 0.0, -0.06), texture=4.0)
    lines = [ribbon(center, left, side + 0.07, side - 0.07, 0.006, -0.02) for side in (3.75, -3.75)]
    write("lines", join(lines))
    dashes = [(i, i + 4) for i in range(6, n - 6, 12)]
    write("dashes", ribbon(center, left, 0.06, -0.06, 0.006, -0.02, dashes))

    near = np.array([np.abs(np.take(curvature, range(i - 8, i + 9), mode="wrap")).max() for i in range(n)])
    curbs = {"curbs_red": [], "curbs_white": []}
    for begin, end in runs(near > 0.025):
        for i in range(begin, end, 3):
            curbs["curbs_red" if (i // 3) % 2 == 0 else "curbs_white"].append((i, min(i + 3, end)))
    for name, ranges in curbs.items():
        write(name, join([ribbon(center, left, side + 0.4, side - 0.4, 0.02, -0.06, ranges) for side in (4.3, -4.3)]))

    tires = [lathe([(0.17, 0.0), (0.27, -0.01), (0.31, 0.04), (0.32, 0.1), (0.31, 0.16), (0.27, 0.21), (0.17, 0.2)], 12) for _ in range(4)]
    write("tires", join([(upright(v) + np.array([0, 0, 0.2 * i]), f) for i, (v, f) in enumerate(tires)]))
    v, f = lathe([(0.0, 0.0), (0.19, 0.0), (0.19, 0.03), (0.13, 0.035), (0.03, 0.5), (0.0, 0.5)], 20)
    write("cone", (upright(v), f))
    v, f = lathe([(0.0, 0.2), (0.105, 0.2), (0.07, 0.33), (0.0, 0.33)], 20)
    write("cone_stripe", (upright(v), f))
    crown = lambda p: union(*[ellipsoid(p, c, r) for c, r in (((0, 0, 0), (1.5, 1.5, 1.25)), ((0.8, 0.5, 0.35), (0.95, 0.95, 0.85)), ((-0.75, 0.55, 0.3), (0.95, 0.9, 0.85)),
                                                               ((0.0, -0.85, 0.35), (0.95, 0.95, 0.8)), ((0.05, 0.05, 1.0), (1.0, 1.0, 0.85)))], k=0.15)
    write("tree", surface(crown, (-1.9, -2.0, -1.4), (1.95, 1.75, 2.0), 0.2))

    with open(os.path.join(FOLDER, "circuit.csv"), "w") as file:
        file.writelines("%.3f,%.3f\n" % tuple(p) for p in center)
    return center, left, curvature


def join(shapes):
    vertices, faces, base = [], [], 0
    for v, f in shapes:
        vertices.append(v)
        faces.append(f + base)
        base += len(v)
    return np.concatenate(vertices), np.concatenate(faces)


def upright(v):
    """From around y to around z"""
    return np.stack([v[:, 0], -v[:, 2], v[:, 1]], axis=1)


# ----------------------------------------------------------------------------------------------------------------------
# The images
# ----------------------------------------------------------------------------------------------------------------------
def make_images():
    random = np.random.default_rng(7)
    def noise(size, cells):
        """It repeats without seams"""
        coarse = random.random((cells, cells))
        return np.array(Image.fromarray((255 * np.tile(coarse, (3, 3))).astype(np.uint8)).resize((3 * size, 3 * size), Image.BICUBIC))[size:2 * size, size:2 * size] / 255 - 0.5

    size = 512
    stripes = np.where((np.arange(size) // (size // 2)) % 2 == 0, 1.0, 0.86)[None, :, None]
    grass = np.array([104, 178, 66.0]) * stripes * (1 + 0.12 * noise(size, 24) + 0.16 * noise(size, 96))[..., None]
    Image.fromarray(np.clip(grass, 0, 255).astype(np.uint8)).save(os.path.join(FOLDER, "grass.png"), optimize=True)
    size = 256
    road = np.array([92, 94, 102.0]) * (1 + 0.10 * noise(size, 8) + 0.30 * noise(size, 128))[..., None]
    Image.fromarray(np.clip(road, 0, 255).astype(np.uint8)).save(os.path.join(FOLDER, "road.png"), optimize=True)

    font = lambda height: ImageFont.truetype("DejaVuSans-Bold.ttf", height)
    checker = np.indices((24, 4)).sum(axis=0) % 2
    Image.fromarray((np.where(checker, 245, 25)).astype(np.uint8)).resize((64, 384), Image.NEAREST).convert("RGB").save(os.path.join(FOLDER, "finish.png"))
    banner = Image.new("RGB", (1024, 128), (236, 92, 38))
    draw = ImageDraw.Draw(banner)
    for i in range(8):
        for j in range(4):
            if (i + j) % 2 == 0:
                for x in (i * 32, 1024 - 256 + i * 32):
                    draw.rectangle((x, j * 32, x + 31, j * 32 + 31), fill=(250, 250, 250))
            else:
                for x in (i * 32, 1024 - 256 + i * 32):
                    draw.rectangle((x, j * 32, x + 31, j * 32 + 31), fill=(30, 30, 34))
    draw.text((512, 62), "CAPY KART", font=font(80), fill=(255, 255, 255), anchor="mm", stroke_width=5, stroke_fill=(90, 34, 14))
    banner.save(os.path.join(FOLDER, "banner.png"), optimize=True)

    # The sky: its four sides in a row, which continue, and the top
    size, scale = 512, 2
    wide, high = 4 * size * scale, size * scale
    y = np.linspace(1, -1, high)  # the height, over the distance
    horizon, zenith = np.array([198, 232, 250.0]), np.array([84, 164, 236.0])
    t = np.clip(y / 0.9, 0, 1)[:, None] ** 0.7
    sky = np.repeat((horizon * (1 - t) + zenith * t)[:, None, :], wide, axis=1).astype(np.uint8)
    image = Image.fromarray(sky)
    draw = ImageDraw.Draw(image)
    def cloud(x, y, r):
        puffs = [(-1.5, 0.15, 0.6), (-0.75, -0.25, 0.85), (0.1, -0.5, 1.0), (0.95, -0.15, 0.8), (1.65, 0.2, 0.5)]
        for dy, color in ((0.16, (214, 230, 243)), (0, (255, 255, 255))):
            for px, py, pr in puffs:
                for shift in (-wide, 0, wide):
                    draw.ellipse((x + shift + r * (px - pr), y + r * (py - pr + dy), x + shift + r * (px + pr), y + r * (min(py + pr, 0.62) + dy)), fill=color)
    for i in range(13):
        cloud((i + 0.6 * random.random()) * wide / 13, high * (0.20 + 0.19 * random.random()), high * (0.025 + 0.045 * random.random()))
    for height, color, waves in ((0.075, (150, 200, 196), 9), (0.04, (124, 188, 128), 14)):  # hills far away
        x = np.arange(0, wide + 8, 8)
        a = 2 * np.pi * x / wide
        h = height * (1 + 0.45 * np.sin(waves * a + 1) + 0.3 * np.sin((waves + 4) * a + 2))
        draw.polygon([(0, high)] + [(int(p), int(high * (0.5 - q / 2))) for p, q in zip(x, h)] + [(wide, high)], fill=color)
    image = image.resize((4 * size, size), Image.LANCZOS)
    for i, name in enumerate(("left", "front", "right", "back")):
        image.crop((i * size, 0, (i + 1) * size, size)).save(os.path.join(FOLDER, "sky_%s.png" % name), optimize=True)
    Image.new("RGB", (size, size), tuple(int(c) for c in zenith)).save(os.path.join(FOLDER, "sky_up.png"))
    Image.new("RGB", (size, size), (124, 188, 128)).save(os.path.join(FOLDER, "sky_down.png"))


# ----------------------------------------------------------------------------------------------------------------------
# The scene, around the kart of kart.xml
# ----------------------------------------------------------------------------------------------------------------------
def make_scene(center, left, curvature):
    random = np.random.default_rng(3)
    n = len(center)
    world, cones = [], []
    add = lambda text, *values: world.append("    " + text % values)
    distance = lambda p: np.linalg.norm(center - np.array(p), axis=1).min()

    # Walls of tires at the outside of the curves
    walls, colors = [], ("tire", "tire", "tire", "white", "red")
    for begin, end in runs(np.abs(curvature) > 0.045):
        side = -np.sign(curvature[(begin + end) // 2 % n])
        for i in np.arange(begin - 6, end + 10):
            p = center[i % n] + left[i % n] * side * 7.6
            if distance(p) > 6.5 and all(np.hypot(*(p - q)) > 0.64 for q in walls):
                walls.append(p)
                add('<geom class="wall" mesh="tires" material="%s" pos="%.2f %.2f 0"/>', colors[len(walls) % 5], *p)
                add('<geom class="wall_hit" size="0.32 0.4" pos="%.2f %.2f 0.4"/>', *p)

    # Cones where it is tempting to cut
    for begin, end in runs(np.abs(curvature) > 0.07):
        side = np.sign(curvature[(begin + end) // 2 % n])
        for i in np.linspace(begin, end, 4):
            i = int(i) % n
            p = center[i] + left[i] * side * 5.4
            cones.append('    <body name="cone_%d" pos="%.2f %.2f 0">\n      <freejoint/>\n      <geom class="cone"/>\n      <geom class="cone_stripe"/>\n    </body>' % (len(cones), *p))

    # The line, and its arch
    p, l = center[0], left[0]
    angle = np.degrees(np.arctan2(-l[0], l[1]))
    add('<body name="arch" pos="%.2f %.2f 0" euler="0 0 %.2f">', *p, angle)
    add('  <geom class="ground" type="plane" size="0.6 3.68 1" material="finish" pos="0 0 0.009"/>')
    for y in (5.3, -5.3):
        add('  <geom type="cylinder" size="0.16 2.2" pos="0 %.1f 2.2" material="white" friction="0.1"/>', y)
        add('  <geom class="look" type="sphere" size="0.28" pos="0 %.1f 4.5" material="red"/>', y)
    add('  <geom class="look" type="box" size="0.12 5.3 0.02" pos="0 0 3.2" material="dark"/>')
    add('  <geom class="look" type="mesh" mesh="banner" pos="-0.13 0 3.85" material="banner"/>')
    add('  <geom class="look" type="mesh" mesh="banner" pos="0.13 0 3.85" euler="0 0 180" material="banner"/>')
    add('  <geom class="look" type="box" size="0.12 5.25 0.62" pos="0 0 3.85" material="dark"/>')
    add('  <geom class="look" type="box" size="0.1 0.95 0.3" pos="-0.1 0 2.85" material="dark"/>')
    for i in range(3):
        add('  <site name="lamp_%d" class="hud" pos="-0.22 %.2f 2.85"/>', i, 0.58 - 0.58 * i)
    add('</body>')

    # A pond, where the capybaras that do not race have a bath
    pond = np.array([-22.0, -8.0])
    add('<geom class="ground" type="ellipsoid" size="9.6 6.6 0.05" pos="%.1f %.1f -0.03" material="sand"/>', *pond)
    add('<geom class="ground" type="ellipsoid" size="8.8 5.8 0.05" pos="%.1f %.1f -0.01" material="water"/>', *pond)

    def capybara(x, y, angle, z=0.0, orange=False, size=1.0):
        add('<body pos="%.2f %.2f %.2f" euler="0 0 %.0f">', x, y, z, angle)
        for mesh, material, q in (("loaf", "fur", (0, 0, 0)), ("head_far", "fur", (0.36, 0, 0.5)), ("nose", "nose", (0.36, 0, 0.5))):
            add('  <geom class="look" type="mesh" mesh="capybara_%s" material="%s" pos="%.2f %.2f %.2f"/>', mesh, material, *q)
        for side in (1, -1):
            add('  <geom class="look" type="sphere" size="0.026" pos="0.475 %.3f 0.745" material="eye"/>', 0.112 * side)
            add('  <geom class="look" type="sphere" size="0.008" pos="0.489 %.3f 0.757" material="white"/>', 0.129 * side)
        if orange:
            add('  <geom class="look" type="sphere" size="0.075" pos="0.34 0 0.88" material="orange"/>')
            add('  <geom class="look" type="ellipsoid" size="0.035 0.018 0.006" pos="0.32 0.01 0.957" euler="0 -20 30" material="leaf"/>')
        add('</body>')

    for x, y, turn, orange in ((-2.5, 0.5, -60, True), (0.2, -1.6, -110, False), (3.2, 0.9, 200, True), (-5.0, -1.8, 20, False), (5.2, -1.2, 150, True)):
        capybara(pond[0] + x, pond[1] + y, turn, -0.22, orange)
    for i in range(7):  # oranges that float
        a, r = 2 * np.pi * random.random(), 0.8 * np.sqrt(random.random())
        add('<geom class="look" type="sphere" size="0.09" pos="%.2f %.2f 0.05" material="orange"/>', pond[0] + 8 * r * np.cos(a), pond[1] + 5 * r * np.sin(a))

    # The public, at each side of the line
    stand = lambda i, d: center[i % n] + left[i % n] * d
    facing = lambda p, q: np.degrees(np.arctan2(*(q - p)[::-1]))
    for k, i in enumerate((-24, -16, -9, 9, 15, 24, 33)):
        for side in (1, -1):
            if random.random() < 0.8:
                p = stand(i + 3 * (side < 0), side * (6.6 + 1.4 * random.random()))
                capybara(*p, facing(p, center[i % n]) + 40 * (random.random() - 0.5), 0, k % 3 == 0)

    # Trees
    trees = []
    low, high = center.min(axis=0) - 24, center.max(axis=0) + 24
    while len(trees) < 90:
        p = low + (high - low) * random.random(2)
        if distance(p) < 11.5 or ((p - pond) ** 2 / np.array([12, 9.5]) ** 2).sum() < 1 or any(np.hypot(*(p - q)) < 4.2 for q in trees):
            continue
        trees.append(p)
        kind, h = random.integers(3), 1.5 + 0.7 * random.random()
        add('<geom class="look" type="cylinder" size="0.22 %.2f" pos="%.2f %.2f %.2f" material="wood"/>', h / 2 + 0.3, *p, h / 2 + 0.27)
        add('<geom class="look" type="mesh" mesh="tree_%d" pos="%.2f %.2f %.2f" euler="0 0 %.0f" material="leaves_%d"/>', kind, *p, h + 1.5, 360 * random.random(), random.integers(3))

    # Hills around
    middle = (low + high) / 2
    for i in range(16):
        a = 2 * np.pi * (i + 0.5 * random.random()) / 16
        r = 1.0 + 0.15 * random.random()
        w = 18 + 14 * random.random()
        add('<geom class="ground" type="ellipsoid" size="%.0f %.0f %.0f" pos="%.0f %.0f -1" euler="0 0 %.0f" material="hill_%d"/>', w, 0.7 * w, 0.32 * w,
            middle[0] + 118 * r * np.cos(a), middle[1] + 108 * r * np.sin(a), np.degrees(a) + 90, i % 2)

    q = center[-8 % n] + left[-8 % n] * 1.6
    scene = SCENE.replace("@WORLD@", "\n".join(world)).replace("@CONES@", "\n".join(cones)).replace("@START@", "%.3f %.3f 0" % tuple(q)).replace("@ANGLE@", "%.2f" % angle)
    with open(os.path.join(FOLDER, "capy_kart.xml"), "w") as file:
        file.write(scene)
    print("scene: %d tires, %d cones" % (len(walls), len(cones)))


SCENE = """<!-- Made by make_models.py: change it there -->
<mujoco model="capy_kart">
  <compiler angle="degree" autolimits="true"/>
  <option timestep="0.002" integrator="implicitfast" cone="elliptic" impratio="10"/>
  <statistic center="0 0 1" extent="20" meansize="0.3"/>
  <visual>
    <global offwidth="1920" offheight="1080"/>
    <headlight ambient="0.42 0.42 0.45" diffuse="0.15 0.15 0.15" specular="0 0 0"/>
    <map znear="0.004" zfar="16" shadowclip="2" fogstart="4" fogend="12"/>
    <quality shadowsize="8192"/>
    <rgba haze="0.78 0.91 0.98 1"/>
  </visual>

  <asset>
    <model name="kart" file="kart.xml"/>
    <texture name="sky" type="skybox" fileright="sky_right.png" fileleft="sky_left.png" fileup="sky_up.png" filedown="sky_down.png" filefront="sky_front.png" fileback="sky_back.png"/>
    <texture name="grass" type="2d" file="grass.png"/>
    <texture name="road" type="2d" file="road.png"/>
    <texture name="finish" type="2d" file="finish.png"/>
    <texture name="banner" type="2d" file="banner.png"/>
    <material name="grass" texture="grass" texrepeat="0.125 0.125" texuniform="true" specular="0" shininess="0"/>
    <material name="road" texture="road" specular="0.05" shininess="0.1"/>
    <material name="finish" texture="finish" specular="0" shininess="0"/>
    <material name="banner" texture="banner" specular="0" shininess="0" emission="0.25"/>
    <material name="white" rgba="0.95 0.95 0.95 1" specular="0.2" shininess="0.3"/>
    <material name="red" rgba="0.90 0.14 0.12 1" specular="0.2" shininess="0.3"/>
    <material name="dark" rgba="0.10 0.10 0.12 1" specular="0.3" shininess="0.4"/>
    <material name="tire" rgba="0.12 0.12 0.13 1" specular="0.1" shininess="0.1"/>
    <material name="cone" rgba="1 0.42 0.06 1" specular="0.2" shininess="0.3"/>
    <material name="sand" rgba="0.88 0.79 0.55 1" specular="0" shininess="0"/>
    <material name="water" rgba="0.22 0.62 0.82 1" specular="0.6" shininess="0.8" reflectance="0.15"/>
    <material name="fur" rgba="0.60 0.40 0.24 1" specular="0.05" shininess="0.1"/>
    <material name="nose" rgba="0.27 0.17 0.12 1" specular="0.3" shininess="0.4"/>
    <material name="eye" rgba="0.04 0.03 0.03 1" specular="1" shininess="1"/>
    <material name="orange" rgba="1 0.60 0.08 1" specular="0.3" shininess="0.4"/>
    <material name="leaf" rgba="0.25 0.58 0.20 1" specular="0.1" shininess="0.1"/>
    <material name="wood" rgba="0.45 0.30 0.19 1" specular="0" shininess="0"/>
    <material name="leaves_0" rgba="0.24 0.55 0.21 1" specular="0" shininess="0"/>
    <material name="leaves_1" rgba="0.33 0.64 0.24 1" specular="0" shininess="0"/>
    <material name="leaves_2" rgba="0.18 0.48 0.26 1" specular="0" shininess="0"/>
    <material name="hill_0" rgba="0.42 0.69 0.33 1" specular="0" shininess="0"/>
    <material name="hill_1" rgba="0.36 0.62 0.36 1" specular="0" shininess="0"/>
    <mesh name="road" file="road.obj" inertia="shell"/>
    <mesh name="lines" file="lines.obj" inertia="shell"/>
    <mesh name="dashes" file="dashes.obj" inertia="shell"/>
    <mesh name="curbs_red" file="curbs_red.obj" inertia="shell"/>
    <mesh name="curbs_white" file="curbs_white.obj" inertia="shell"/>
    <mesh name="banner" vertex="0 5.25 -0.62  0 -5.25 -0.62  0 -5.25 0.62  0 5.25 0.62  0.01 0 0" face="0 1 2  0 2 3" texcoord="0 1  1 1  1 0  0 0  0 0" inertia="shell"/>
    <mesh name="tires" file="tires.obj"/>
    <mesh name="cone" file="cone.obj"/>
    <mesh name="cone_stripe" file="cone_stripe.obj"/>
    <mesh name="tree_0" file="tree.obj"/>
    <mesh name="tree_1" file="tree.obj" scale="0.85 0.85 1.25"/>
    <mesh name="tree_2" file="tree.obj" scale="1.2 1.1 0.9"/>
    <mesh name="capybara_loaf" file="capybara_loaf.obj"/>
    <mesh name="capybara_head_far" file="capybara_head_far.obj"/>
    <mesh name="capybara_nose" file="capybara_nose.obj"/>
  </asset>

  <default>
    <default class="hud">
      <site size="0.001" rgba="0 0 0 0" group="4"/>
    </default>
    <default class="look">
      <geom contype="0" conaffinity="0" group="1" mass="0"/>
    </default>
    <default class="ground">
      <geom contype="0" conaffinity="0" group="1" mass="0" castshadow="false"/>
    </default>
    <default class="wall">
      <geom type="mesh" contype="0" conaffinity="0" group="1"/>
    </default>
    <default class="wall_hit">
      <geom type="cylinder" friction="0.1" priority="2" solref="0.03 0.7" group="3"/>
    </default>
    <default class="cone">
      <geom type="mesh" mesh="cone" material="cone" mass="1.5" friction="0.6"/>
    </default>
    <default class="cone_stripe">
      <geom type="mesh" mesh="cone_stripe" material="white" contype="0" conaffinity="0" group="1" mass="0"/>
    </default>
  </default>

  <worldbody>
    <frame pos="@START@" euler="0 0 @ANGLE@">
      <attach model="kart" prefix="kart_"/>
    </frame>
    <body name="chase" mocap="true" pos="0 0 2">
      <camera name="chase" fovy="60"/>
      <site name="chase_message" class="hud" pos="0 0.2 -1"/>
      <site name="chase_race" class="hud" pos="0 0.48 -1"/>
      <site name="chase_turbo" class="hud" pos="0.36 -0.41 -1"/>
      <site name="chase_speed" class="hud" pos="0.36 -0.50 -1"/>
    </body>
    <geom name="ground" type="plane" castshadow="false" size="0 0 1" friction="1.35" group="3"/>
    <geom class="ground" name="grass" type="plane" size="260 260 1" pos="0 0 -0.03" material="grass"/>
    <geom class="ground" name="road" type="mesh" mesh="road" material="road"/>
    <geom class="ground" name="lines" type="mesh" mesh="lines" material="white"/>
    <geom class="ground" name="dashes" type="mesh" mesh="dashes" material="white"/>
    <geom class="ground" name="curbs_red" type="mesh" mesh="curbs_red" material="red"/>
    <geom class="ground" name="curbs_white" type="mesh" mesh="curbs_white" material="white"/>
@CONES@
@WORLD@
  </worldbody>
</mujoco>
"""


if __name__ == "__main__":
    os.makedirs(FOLDER, exist_ok=True)
    make_kart()
    make_capybara()
    center, left, curvature = make_circuit()
    print("circuit: %.0f m, the tightest radius is %.1f m" % (len(center) * SAMPLE, 1 / np.abs(curvature).max()))
    make_images()
    make_scene(center, left, curvature)
