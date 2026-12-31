#!/usr/bin/env python3
"""Make the crackling of a campfire, bin/sounds/fire/crackle.ogg, out of shaped noise and snaps. It loops.

Usage: make_fire_sound.py <output folder>
Needs numpy and ffmpeg. A recording of the same name can take its place.
"""
import subprocess
import sys

import numpy as np

RATE, SECONDS = 44100, 13
N = RATE * SECONDS
rng = np.random.default_rng(3)


def noise(low, high, tilt):
    """Noise between two frequencies that repeats without a seam. Tilt is in decibels per octave."""
    f = np.fft.rfftfreq(N, 1 / RATE)
    f[0] = 1.0
    shape = 1 / (1 + (low / f) ** 4) / (1 + (f / high) ** 4) * (f / 1000) ** (tilt / 6.02)
    x = np.fft.irfft(shape * np.exp(2j * np.pi * rng.random(len(f))), N)
    return x / np.sqrt(np.mean(x**2))


def swell(slowest, count, depth):
    """A slow, uneven rise and fall around 1 that repeats without a seam."""
    t = np.arange(N) / N
    x = sum(np.sin(2 * np.pi * (k * t + rng.random())) / np.sqrt(k) for k in range(slowest, slowest + count))
    return 1 + depth * x / np.abs(x).max()


def snaps(rate, shortest, longest, low, high):
    """Wood that splits: a sharp edge, and a short ring. They come in flurries, and wrap round the end."""
    out = np.zeros(N)
    for start in np.flatnonzero(rng.random(N) < rate * np.clip(swell(3, 14, 1.3), 0, None) ** 2 / RATE):
        seconds, pitch = rng.uniform(shortest, longest), np.exp(rng.uniform(np.log(low), np.log(high)))
        t = np.arange(int(seconds * 6 * RATE)) / RATE
        snap = np.exp(-t / seconds) * np.minimum(t * 12000, 1) * (0.6 * rng.standard_normal(len(t)) + np.sin(2 * np.pi * pitch * t))
        out[(start + np.arange(len(t))) % N] += snap * rng.uniform(0.15, 1) ** 3
    return out


roar = 0.10 * noise(60, 420, -4) * swell(4, 18, 0.5) + 0.018 * noise(900, 6000, -4) * swell(5, 25, 0.7)
x = roar + 0.9 * snaps(9, 0.001, 0.004, 1200, 5200) + 1.1 * snaps(1.1, 0.004, 0.012, 500, 1800)
x = np.tanh(1.2 * (x - x.mean()))
x *= 0.8 / np.abs(x).max()
subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "f32le", "-ar", str(RATE), "-ac", "1", "-i", "-", "-map_metadata", "-1",
                "-fflags", "+bitexact", "-flags:a", "+bitexact", "-c:a", "libvorbis", "-q:a", "4", f"{sys.argv[1]}/crackle.ogg"],
               input=x.astype("<f4").tobytes(), check=True)
