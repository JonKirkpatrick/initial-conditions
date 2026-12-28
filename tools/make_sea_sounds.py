#!/usr/bin/env python3
"""Make the sounds of the sea in bin/sounds/sea out of shaped noise and bubbles.

Usage: make_sea_sounds.py <output folder>
Needs numpy and ffmpeg. Any of the files can be replaced by a recording of the same name.
Those that loop must end as they begin.
"""
import subprocess
import sys
import numpy as np

RATE = 44100
rng = np.random.default_rng(7)


def noise(seconds, low, high, tilt=0.0):
    """Noise between two frequencies that repeats without a seam. Tilt is in decibels per octave."""
    n = int(seconds * RATE)
    f = np.fft.rfftfreq(n, 1 / RATE)
    f[0] = 1.0
    shape = 1 / (1 + (low / f) ** 4) / (1 + (f / high) ** 4) * (f / 1000) ** (tilt / 6.02)
    x = np.fft.irfft(shape * np.exp(2j * np.pi * rng.random(len(f))), n)
    return x / np.sqrt(np.mean(x**2))


def swell(seconds, slowest, count, depth):
    """A slow, uneven rise and fall around 1 that repeats without a seam."""
    t = np.arange(int(seconds * RATE)) / RATE
    x = sum(np.sin(2 * np.pi * (k * t / seconds + rng.random())) / np.sqrt(k) for k in range(slowest, slowest + count))
    return 1 + depth * x / np.abs(x).max()


def curve(seconds, points):
    """An envelope through (time, level) points, smooth enough not to click."""
    t = np.arange(int(seconds * RATE)) / RATE
    x = np.interp(t, *zip(*points))
    width = int(0.004 * RATE)
    return np.convolve(np.pad(x, width, mode="edge"), np.hanning(2 * width + 1) / width, "same")[width:-width]


def bubbles(seconds, rate, low, high, wraps=False):
    """Air closing up under water: short tones that rise as they fade. Rate is per second, or an envelope of it."""
    n = int(seconds * RATE)
    rate = np.broadcast_to(rate, n)
    out = np.zeros(n)
    for start in np.flatnonzero(rng.random(n) < rate / RATE):
        f = np.exp(rng.uniform(np.log(low), np.log(high)))
        length = min(int(RATE * 14 / f * rng.uniform(0.6, 1.4)), n)
        t = np.arange(length) / RATE
        tone = np.sin(2 * np.pi * f * (t + 0.6 * t**2 / (length / RATE))) * np.exp(-t * f / 3.2) * np.minimum(t * 800, 1)
        tone *= rng.uniform(0.2, 1.0) ** 2 * np.minimum((length - np.arange(length)) / 200, 1)
        at = np.arange(start, start + length)
        if wraps:
            out[at % n] += tone
        else:
            out[at[at < n]] += tone[at < n]
    return out


def save(name, x, level):
    """Level is the root mean square of the loudest fifth of a second, or lower if peaks need it."""
    x = x - x.mean()
    window = min(RATE // 5, len(x))
    loudest = np.sqrt(np.convolve(x**2, np.ones(window) / window, "valid").max())
    x = x * min(level / loudest, 0.9 / np.abs(x).max())
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "f32le", "-ar", str(RATE), "-ac", "1", "-i", "-",
                    "-map_metadata", "-1", "-fflags", "+bitexact", "-flags:a", "+bitexact",
                    "-c:a", "libvorbis", "-q:a", "4", f"{sys.argv[1]}/{name}.ogg"], input=x.astype("<f4").tobytes(), check=True)


# Many waves too far off to tell apart. Loops
T = 18
save("wash", noise(T, 60, 500, -3) * swell(T, 2, 6, 0.45) + 0.45 * noise(T, 400, 3500, -4) * swell(T, 2, 7, 0.6), 0.16)

# Small waves against whatever floats. Loops
T = 14
save("lapping", 0.10 * noise(T, 150, 900, -3) * swell(T, 5, 12, 0.8)
     + bubbles(T, 5 * swell(T, 4, 10, 0.95), 250, 900, wraps=True), 0.10)

# One wave that tips over, runs up the beach and fizzes away
for i, (rise, crash) in enumerate([(0.9, 1.0), (1.2, 0.8), (0.7, 1.15)], 1):
    T = 6.5
    body = noise(T, 45, 260, -3) * curve(T, [(0, 0), (rise, 0.7), (rise + 0.25, 1), (rise + 1.3, 0.35), (4, 0.05), (6, 0)])
    foam = noise(T, 300, 2600, -3) * curve(T, [(0, 0), (rise * 0.8, 0.12), (rise + 0.2, 1), (rise + 1.2, 0.55), (4.2, 0.14), (6.4, 0)])
    fizz = noise(T, 2500, 9000, -5) * curve(T, [(0, 0), (rise, 0.05), (rise + 0.6, 0.6), (rise + 2.2, 0.45), (6.4, 0)])
    rough = 1 + 0.35 * np.clip(noise(T, 6, 28), -2, 2)
    save(f"breaker_{i}", (0.8 * crash * body + foam) * rough + 0.35 * fizz
         + 0.5 * bubbles(T, curve(T, [(0, 0), (rise, 40), (rise + 1.5, 90), (5, 15), (6, 0)]), 500, 2600), 0.20)

# Something falls in: a slap, the water it throws up, and the hole closing
for name, T, low, high, close, pitch in [("plop_1", 0.8, 500, 4500, 0.07, (350, 1100)), ("plop_2", 0.8, 700, 5500, 0.05, (450, 1500)),
                                         ("splash_1", 1.8, 130, 3000, 0.16, (160, 900)), ("splash_2", 1.8, 170, 3600, 0.2, (200, 1100))]:
    slap = noise(T, low, high, -3) * curve(T, [(0, 0), (0.008, 1), (0.06, 0.45), (close + 0.1, 0.5), (T * 0.5, 0.12), (T * 0.95, 0)])
    rain = noise(T, 2000, 8000, -4) * curve(T, [(0, 0), (0.02, 0.3), (T * 0.3, 0.35), (T * 0.95, 0)])
    air = bubbles(T, curve(T, [(0, 0), (close, 0), (close + 0.02, 130), (T * 0.5, 35), (T * 0.8, 0)]), *pitch)
    save(name, slap + 0.35 * rain + 0.8 * air, 0.20)

# An arm pulled through the water, and a foot
for i in (1, 2):
    T = 1.1
    pull = noise(T, 220, 1700, -4) * curve(T, [(0, 0), (0.12, 0.5), (0.35, 1), (0.6, 0.4), (1.05, 0)])
    save(f"stroke_{i}", pull * (1 + 0.3 * np.clip(noise(T, 8, 25), -2, 2))
         + 0.6 * bubbles(T, curve(T, [(0, 0), (0.25, 10), (0.5, 55), (0.9, 10), (1, 0)]), 280, 1100), 0.13)
    T = 0.7
    step = noise(T, 300, 3200, -3) * curve(T, [(0, 0), (0.015, 0.8), (0.12, 0.5), (0.25, 0.75), (0.65, 0)])
    save(f"wade_{i}", step + 0.6 * bubbles(T, curve(T, [(0, 0), (0.1, 70), (0.35, 30), (0.6, 0)]), 400, 1500), 0.15)

# With the ears under water: a dull rumble, and bubbles close by. Loops
T = 16
save("under", noise(T, 35, 160, -4) * swell(T, 2, 6, 0.35) + 0.10 * noise(T, 160, 600, -8) * swell(T, 3, 9, 0.6)
     + 0.5 * bubbles(T, 2.2 * swell(T, 2, 9, 1.0), 180, 520, wraps=True), 0.13)
