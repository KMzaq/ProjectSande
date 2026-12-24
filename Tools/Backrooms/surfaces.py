"""Generate seamless Backrooms material maps with NumPy and Pillow.

Run with `python surfaces.py OUTPUT_DIRECTORY`. UV repeats cover 240 cm
(wallpaper), 240 or 120 cm (carpet) and 120 cm (acoustic board). Color maps are
sRGB. Import normals as DirectX and roughness as linear grayscale.
"""

from pathlib import Path
import sys

import numpy as np
from PIL import Image


SIZE = 1024
X = np.arange(SIZE, dtype=np.float32)[None, :]
Y = X.T


def _noise(rng, columns, rows=None):
    """Smooth random field. The bicubic kernel samples a wrapped border."""
    grid = rng.standard_normal((rows or columns, columns), dtype=np.float32)
    image = Image.fromarray(np.pad(grid, 3, mode="wrap"))
    scaled = image.resize((SIZE, SIZE), Image.Resampling.BICUBIC,
                          box=(3.25, 3.25, columns + 3.25, grid.shape[0] + 3.25))
    field = np.asarray(scaled)
    return (field - field.mean()) / field.std()


def _smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def _strands(rng, count, length, width, direction=None):
    """Scatter tapered fibers or pits. Wrap each footprint across the tile."""
    x, y = rng.random((2, count), dtype=np.float32) * SIZE
    ix, iy = x.astype(np.int32), y.astype(np.int32)
    angle = rng.random(count, dtype=np.float32) * np.pi
    if direction is not None:
        angle = direction[iy, ix] + (angle - np.pi / 2) * .62
    c, s = np.cos(angle), np.sin(angle)
    size = rng.random((3, count), dtype=np.float32)
    half = length * (.3 + .7 * size[0])
    radius = width * (.45 + .55 * size[1])
    depth = .4 + .6 * size[2]
    field = np.zeros((SIZE, SIZE), dtype=np.float32)
    reach = int(np.ceil(max(length, width)))
    for j in range(-reach, reach + 1):
        dy = (iy + j - y).astype(np.float32)
        for i in range(-reach, reach + 1):
            dx = (ix + i - x).astype(np.float32)
            dist = ((dx * c + dy * s) / half) ** 2 + ((dx * s - dy * c) / radius) ** 2
            inside = dist < 1
            coords = ((iy[inside] + j) % SIZE, (ix[inside] + i) % SIZE)
            np.maximum.at(field, coords, depth[inside] * (1 - dist[inside]))
    return field


def _print(x, y):
    """One mirrored sprig with a cut vein in each curling leaf."""
    stem = _smooth(1.7, .5, x) * _smooth(139, 113, y) * _smooth(27, 45, y)
    bud = _smooth(1.15, .87, (x / 4.3) ** 2 + ((y - 40) / 13) ** 2)
    ink = np.maximum(stem, bud)
    for root, tip, span, width in ((67, 34, 13, 6), (83, 45, 24, 8),
                                   (101, 59, 34, 9), (116, 79, 33, 8),
                                   (123, 99, 24, 5)):
        t = np.minimum(x / span, 1)
        arc = np.maximum(0, np.sin(t * np.pi))
        mid = root + (tip - root) * t + 4 * arc
        leaf = _smooth(.6, -.6, abs(y - mid) - width * arc ** .8)
        vein = _smooth(1.05, .2, abs(y - mid)) * _smooth(.75, .25, t)
        ink = np.maximum(ink, leaf * (1 - .85 * vein) * (x < span))
    return ink


def _wallpaper(rng):
    fade = _noise(rng, 8, 6)
    wash = _noise(rng, 23, 15)
    fleck = _noise(rng, 97)
    paper = _noise(rng, 640, 408)
    grain = _noise(rng, 438, 70)

    # Four 60 cm rolls, with slight print drift and an irregular raised join.
    u = X + .6 * _noise(rng, 9, 5) + .2 * _noise(rng, 84)
    v = Y + .8 * _noise(rng, 8, 7) + .2 * _noise(rng, 89)
    join = (u + 128 - 21) % 256 - 128
    seam = np.exp(-join ** 2 / .8)
    lift = np.exp(-((join - 1.8) / 2.4) ** 2)
    x = abs(((u * 12 / SIZE) % 1) - .5) * 100
    y = (v * 7 / SIZE % 1) * 160
    # Interlocking ogee arches enclose alternating dark and faded sprigs.
    arch = 25 * (1 - np.cos(y * np.pi / 80))
    edge = abs(x - arch)
    border = .72 * _smooth(2.2, .6, edge) + .46 * _smooth(1.1, .1, abs(edge - 3.9))
    ink = np.maximum(border, _print(x, y))
    ink = np.maximum(ink, .63 * _print(50 - x, (y + 80) % 160))
    ink *= np.clip(.86 + .12 * wash + .09 * fleck + .07 * paper, .25, 1)
    aged = _smooth(.23, 2.35, .64 * fade + .49 * wash + .19 * fleck + .11 * grain)
    tone = (-2.8 * fade + 2.1 * wash + 1.6 * fleck + 1.5 * grain + 2.3 * paper
            - 29 * seam + 5 * lift)
    color = (tone[..., None] - ink[..., None] * [30, 32, 26]
             - aged[..., None] * [13, 16, 19])
    height = .13 * paper + .1 * grain + .07 * fleck + .12 * ink + .46 * lift - .4 * seam
    roughness = .79 + .025 * wash + .04 * paper - .055 * ink - .06 * aged
    return color, height, roughness


def _carpet(rng):
    # A broken tide line and patches of crushed nap, independent of tuft grain.
    wear = _noise(rng, 7, 5)
    cloud = _noise(rng, 14)
    mottling = _noise(rng, 43)
    dust = _noise(rng, 157)
    damp = .74 * wear + .6 * cloud + .26 * mottling + .11 * dust
    stain = _smooth(.93, 1.63, damp)
    ring = np.exp(-((damp - 1.31) / .16) ** 2)
    nap = _noise(rng, 32, 17)
    tufts = _strands(rng, 320000, 3.3, 1.25, 1.57 + .43 * nap)
    thread = _noise(rng, 520, 258)
    pile = .78 * tufts + .06 * thread
    tone = (2.5 * wear + 3.2 * cloud + 3.5 * mottling + 3.6 * dust
            + 3 * nap + 62 * pile + 3.8 * thread)
    color = (tone[..., None] - stain[..., None] * [25, 22, 16]
             - ring[..., None] * [8, 7, 4])
    height = pile * (1.38 - .35 * stain) + .15 * nap + .17 * dust
    roughness = .93 - .115 * stain + .02 * dust - .035 * thread
    return color, height, roughness


def _acoustic(rng):
    # Pressed mineral fibers, fine fissures and irregular elongated pinholes.
    age = _noise(rng, 5)
    pulp = _noise(rng, 52)
    fleck = _noise(rng, 242)
    fiber = _strands(rng, 87000, 4.4, .96)
    tooth = _noise(rng, 573)
    pores = _strands(rng, 16600, 3.45, 1.9)
    holes = _smooth(.015, .63, pores) * np.clip(.85 + .14 * pulp, .47, 1)
    cracks = _smooth(1.4, 2.6, .88 * fleck + .32 * pulp + .32 * tooth)
    tone = 2.8 * age + 2.4 * pulp + 3 * fleck + 3.6 * tooth + 19 * fiber
    color = (tone - 99 * holes - 29 * cracks)[..., None]
    height = .1 * tooth + .11 * fleck + .42 * fiber - .91 * holes - .37 * cracks
    roughness = .87 + .032 * tooth + .095 * holes + .03 * pulp
    return color, height, roughness


def _normal(height):
    # DirectX tangent space: UV's +V points down. Heights are in texels.
    dx = (np.roll(height, 1, axis=1) - np.roll(height, -1, axis=1)) * .5
    dy = (np.roll(height, 1, axis=0) - np.roll(height, -1, axis=0)) * .5
    normal = np.stack((dx, dy, np.ones_like(height)), axis=-1)
    normal /= np.linalg.norm(normal, axis=-1, keepdims=True)
    return 127.5 * (normal + 1)


def generate(out_dir):
    """Write three RGB base colors, three RGB normals and three L roughness maps."""
    out_dir = Path(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    for name, make, mean, seed in (
        ("Wallpaper", _wallpaper, (213, 189, 114), 417),
        ("Carpet", _carpet, (150, 128, 87), 751),
        ("Acoustic", _acoustic, (211, 205, 177), 169),
    ):
        color, height, roughness = make(np.random.default_rng(seed))
        color = mean + (color - color.mean(axis=(0, 1)))
        for suffix, pixels in (("C", color), ("N", _normal(height)), ("R", roughness * 255)):
            image = Image.fromarray(np.clip(np.rint(pixels), 0, 255).astype(np.uint8))
            image.save(out_dir / f"T_BR_{name}_{suffix}.png")


if __name__ == "__main__":
    generate(sys.argv[1])
