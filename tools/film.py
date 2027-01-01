#!/usr/bin/env python3
"""Cuts the clips of "make play NAME=film" into the demo film, with titles, music and sounds of the game.

    python3 tools/film.py            writes build/tests/tools/clips/demo.mp4, as large as the clips are
    python3 tools/film.py --plan     only says when each clip starts

Needs ffmpeg and Pillow. With other music, change MUSIC and the numbers by it, and then CUTS, as they follow its beat.
"""

import json
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parent.parent
BIN, CLIPS = ROOT / "bin", ROOT / "build/tests/tools/clips"
FPS = 30

# Seconds in the music: where it ends, a beat, where it gets loud, and where it does so again after a calm part
MUSIC, ENDS, BEAT, LOUD, AGAIN = "music/title_menu.mp3", 99.5, 0.6663, 36.42, 74.12
BEFORE, ACTION = 20, 41             # Beats of film before it gets loud, and from there until the calm part
STARTS = LOUD - BEFORE * BEAT       # Where in the music the film starts
CALM = AGAIN - LOUD - ACTION * BEAT # Seconds

# Clip, where in it to start, how long, and a caption
CUTS = [
    ("harbour", 0, 10.5 * BEAT, None), ("choose", 0, 9.5 * BEAT, None),
    # It gets loud
    ("roll", 0.5, 5 * BEAT, "Yarō rolls"), ("spring", 0.2, 5 * BEAT, "Tomosuke bounces"), ("glide", 0, 7 * BEAT, "Ojō glides"),
    ("buggy", 0, 5 * BEAT, "Drive it"), ("walker", 0, 4 * BEAT, "Walk it"), ("boat", 0, 5 * BEAT, "Sail it"),
    ("dive", 0, 4 * BEAT, "Sink it (on purpose)"), ("plane", 0.3, 6 * BEAT, "Fly it"),
    # It is calm
    ("bear", 0, 0.26 * CALM, "Meet the neighbours"), ("fox", 0, 0.215 * CALM, None), ("pine", 0, 0.235 * CALM, None), ("puffins", 0.3, 0.29 * CALM, None),
    # It gets loud again
    ("caribou", 0, 5 * BEAT, None), ("sunset", 0, 5 * BEAT, None), ("eclipse", 0, 6.5 * BEAT, "Total eclipse included"),
    ("dusk", 0, 7 * BEAT, None), ("fire", 0, 9.5 * BEAT, None), ("moon", 0, 6, None),
]
# Sound, the clip it belongs to, and how loud
SOUNDS = [("sea/wash.ogg", "harbour", 0.9), ("sea/lapping.ogg", "boat", 0.8), ("sea/under.ogg", "dive", 1.0),
          ("fire/crackle.ogg", "fire", 1.1), ("sea/lapping.ogg", "moon", 1.1)]
# As the README asks for
CREDITS = ["Roads, water and buildings © OpenStreetMap contributors",
           "Elevation: Copernicus WorldDEM-30 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018",
           "provided under COPERNICUS by the European Union and ESA; all rights reserved", "Sea depth: NOAA NCEI / GEBCO"]

AMBER, WHITE, GREY = (255, 190, 60), (255, 255, 255), (215, 215, 215)
W, H = 1920, 1080  # Titles are laid out for this, and then scaled


def title(name, size, lines, band=None):
    """A transparent picture of lines of text, each with its place, anchor, size and colour, and a soft shadow."""
    scale = size[0] / W
    image = Image.new("RGBA", size)
    draw = ImageDraw.Draw(image)
    if band:
        draw.rectangle([0, band[0] * scale, size[0], band[1] * scale], fill=(0, 0, 0, 205))
    for text, x, y, anchor, height, colour in lines:
        font = ImageFont.truetype(BIN / "fonts/good-timing-bd.otf", height * scale)
        draw.text((x * scale, y * scale), text, font=font, fill=colour, anchor=anchor)
    shadow = Image.new("RGBA", size)
    shadow.putalpha(image.getchannel("A").filter(ImageFilter.GaussianBlur(9 * scale)).point(lambda a: min(255, int(a * 1.5))))
    shadow.alpha_composite(image)
    path = CLIPS / f"title_{name}.png"
    shadow.save(path)
    return path


def main():
    starts, total = {}, 0.0
    for clip, _, seconds, _ in CUTS:
        starts[clip] = total
        total += seconds
    if "--plan" in sys.argv:
        for clip, start in starts.items():
            print(f"{start:6.2f} {clip}")
        return print(f"{total:6.2f} the end")
    missing = [clip for clip in starts if not (CLIPS / f"{clip}.mp4").exists()]
    if missing:
        sys.exit(f'First film them: make play NAME=film ARGS="{" ".join(missing)}"')
    stream = json.loads(subprocess.check_output(["ffprobe", "-v", "error", "-select_streams", "v", "-show_entries", "stream=width,height",
                                                 "-of", "json", CLIPS / f"{CUTS[0][0]}.mp4"]))["streams"][0]
    size = stream["width"], stream["height"]

    # Picture, from, until, seconds to fade
    titles = [(title("start", size, [("INITIAL CONDITIONS", W / 2, 400, "mm", 118, AMBER),
                                     ("An open world around St. John's, Newfoundland", W / 2, 510, "mm", 40, WHITE)]), 1.2, CUTS[0][2] - 0.4, 0.6),
              (title("end", size, [("INITIAL CONDITIONS", W / 2, 330, "mm", 104, AMBER), ("A work in progress", W / 2, 430, "mm", 40, WHITE)]
                     + [(line, W / 2, 900 + 36 * i, "mm", 20, GREY) for i, line in enumerate(CREDITS)], band=(868, 1040)),
               starts["moon"] + 0.5, total - 0.3, 0.6)]
    for clip, _, seconds, caption in CUTS:
        if caption:
            picture = title(clip, size, [(caption, 90, H - 100, "ls", 56, AMBER)])
            titles.append((picture, starts[clip] + 0.12, starts[clip] + seconds - 0.15, 0.2))

    inputs, graph = [], []
    for i, (clip, begin, seconds, _) in enumerate(CUTS):
        inputs += ["-i", CLIPS / f"{clip}.mp4"]
        first = round(begin * FPS)
        frames = round((starts[clip] + seconds) * FPS) - round(starts[clip] * FPS)
        graph.append(f"[{i}:v]trim=start_frame={first}:end_frame={first + frames},setpts=PTS-STARTPTS,scale={size[0]}:{size[1]},setsar=1[v{i}]")
    graph.append("".join(f"[v{i}]" for i in range(len(CUTS))) + f"concat=n={len(CUTS)}:v=1[film0]")
    for i, (picture, begin, end, fade) in enumerate(titles):
        inputs += ["-loop", "1", "-framerate", str(FPS), "-t", f"{total:.3f}", "-i", picture]
        graph.append(f"[{len(CUTS) + i}:v]format=rgba,fade=in:st={begin:.3f}:d={fade}:alpha=1,fade=out:st={end - fade:.3f}:d={fade}:alpha=1[title{i}]")
        graph.append(f"[film{i}][title{i}]overlay=enable='between(t,{begin:.3f},{end:.3f})':eof_action=pass[film{i + 1}]")
    graph.append(f"[film{len(titles)}]fade=in:d=0.8,fade=out:st={total - 1:.3f}:d=1,format=yuv420p[video]")

    music = len(CUTS) + len(titles)
    stereo = "aresample=48000,aformat=channel_layouts=stereo"
    inputs += ["-ss", f"{STARTS:.3f}", "-i", BIN / MUSIC]
    graph.append(f"[{music}:a]{stereo},afade=in:d=1.2,afade=out:st={min(total, ENDS - STARTS) - 3.5:.3f}:d=3.4,apad,atrim=0:{total:.3f}[music]")
    lengths = {clip: seconds for clip, _, seconds, _ in CUTS}
    for i, (sound, clip, volume) in enumerate(SOUNDS):
        inputs += ["-stream_loop", "-1", "-i", BIN / "sounds" / sound]
        graph.append(f"[{music + 1 + i}:a]{stereo},atrim=0:{lengths[clip]:.3f},volume={volume},afade=in:d=0.3,"
                     f"afade=out:st={lengths[clip] - 0.5:.3f}:d=0.5,adelay={round(starts[clip] * 1000)}:all=1[sound{i}]")
    graph.append("[music]" + "".join(f"[sound{i}]" for i in range(len(SOUNDS)))
                 + f"amix=inputs={len(SOUNDS) + 1}:normalize=0:duration=longest,atrim=0:{total:.3f},loudnorm=I=-15:TP=-1.5:LRA=11,aresample=48000[audio]")

    out = CLIPS / "demo.mp4"
    subprocess.run(["ffmpeg", "-v", "error", "-y", *inputs, "-filter_complex", ";".join(graph), "-map", "[video]", "-map", "[audio]",
                    "-c:v", "libx264", "-preset", "medium", "-crf", "21", "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart",
                    "-t", f"{total:.3f}", out], check=True)
    print(f"{out.relative_to(ROOT)}, {total:.0f} seconds")


if __name__ == "__main__":
    main()
