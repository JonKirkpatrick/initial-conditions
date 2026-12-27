#!/usr/bin/env python3
"""Convert an equirectangular height map into the tangent normal map used by orbFancy.frag.

Usage: height_to_sphere_normal.py <height> <output.png> <strength> <distance>
Strength and distance are the values of the Blender Bump node, for a sphere of radius 1.
"""
import sys
import numpy as np
from PIL import Image, ImageFilter

src, dst, strength, distance = sys.argv[1], sys.argv[2], float(sys.argv[3]), float(sys.argv[4])

# A light blur hides JPEG blocking, which would otherwise show up as surface noise.
image = Image.open(src).convert("L").filter(ImageFilter.GaussianBlur(1.5))
height = np.asarray(image, dtype=np.float64) / 255.0
rows, cols = height.shape

polar = (np.arange(rows) + 0.5) / rows * np.pi             # 0 at the top of the sphere
sin_polar = np.maximum(np.sin(polar), 0.02)[:, None]       # keep the poles finite

d_lon = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) / (2 * 2 * np.pi / cols) / sin_polar
d_polar = np.gradient(height, np.pi / rows, axis=0)

bumped = np.stack([-d_lon * distance, -d_polar * distance, np.ones_like(height)], -1)
bumped /= np.linalg.norm(bumped, axis=-1, keepdims=True)
normal = np.array([0.0, 0.0, 1.0]) * (1 - strength) + bumped * strength
normal /= np.linalg.norm(normal, axis=-1, keepdims=True)

Image.fromarray(np.round((normal * 0.5 + 0.5) * 255).astype(np.uint8)).save(dst, optimize=True)
