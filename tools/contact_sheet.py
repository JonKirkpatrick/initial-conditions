#!/usr/bin/env python3
"""Puts all pictures of a folder on one numbered sheet. Needs Pillow.

Usage: contact_sheet.py <folder> <sheet.jpg>
"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

WIDTH, HEIGHT, TEXT, COLUMNS = 640, 360, 30, 4

pictures = sorted(Path(sys.argv[1]).glob("*.png"))
if not pictures:
    sys.exit(f"No pictures in {sys.argv[1]}")
sheet = Image.new("RGB", (WIDTH * COLUMNS, (HEIGHT + TEXT) * -(-len(pictures) // COLUMNS)), (18, 18, 20))
draw = ImageDraw.Draw(sheet)
for i, path in enumerate(pictures):
    x, y = i % COLUMNS * WIDTH, i // COLUMNS * (HEIGHT + TEXT)
    sheet.paste(Image.open(path).convert("RGB").resize((WIDTH, HEIGHT), Image.LANCZOS), (x, y))
    draw.text((x + 8, y + HEIGHT + 3), path.stem.replace("_", " "), fill=(230, 230, 230), font=ImageFont.load_default(20))
sheet.save(sys.argv[2], quality=92)
