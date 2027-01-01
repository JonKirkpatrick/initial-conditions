#!/usr/bin/env python3
"""Looks into region files, and changes their levels. docs/region-format.md describes the format.

    python3 tools/region.py show bin/locations/Kenora.region               what it is
    python3 tools/region.py check bin/locations/Kenora.region              whether every part is whole
    python3 tools/region.py get-level bin/locations/Kenora.region kenora.txt
    python3 tools/region.py set-level bin/locations/Kenora.region kenora.txt
    python3 tools/region.py landmarks bin/locations/Kenora.region          what it lists, the most important first
    python3 tools/region.py get bin/locations/Kenora.region HGHT 7 7 tile.bin    any part, unpacked
    python3 tools/region.py set-info bin/locations/Kenora.region author "A name"  or title

It needs nothing but Python. Don't change a region while the game is packing it.
"""

import json
import os
import struct
import sys
import zlib
from collections import Counter

SIGNATURE = b"\x89RGN\r\n\x1a\n"
SLOTS, SLOT, BEGINNING = 16, struct.Struct("<QQIIII"), 80
LINE = struct.Struct("<4siiIQIIII")
PLAIN, DEFLATED, NUMBERS = range(3)


class Region:
    def __init__(self, path):
        self.path = path
        with open(path, "rb") as file:
            self.data = file.read()
        if self.data[:8] != SIGNATURE or len(self.data) < BEGINNING:
            raise ValueError(f"{path} is not a region")
        version, = struct.unpack_from("<I", self.data, 8)
        if version != 1:
            raise ValueError(f"{path} has version {version}, and this knows version 1")
        slots = [SLOT.unpack_from(self.data, SLOTS + i * SLOT.size) for i in range(2)]
        for i, (edition, at, count, total, _, own) in sorted(enumerate(slots), key=lambda s: -s[1][0]):
            raw = self.data[SLOTS + i * SLOT.size:][:SLOT.size - 4]
            lines = self.data[at:at + count * LINE.size]
            if edition and own == zlib.crc32(raw) and len(lines) == count * LINE.size and total == zlib.crc32(lines):
                self.edition = edition
                self.parts = {(kind.decode("ascii", "replace"), row, col): (packing, start, stored, full, check)
                              for kind, row, col, packing, start, stored, full, check, _ in LINE.iter_unpack(lines)}
                return
        raise ValueError(f"{path}: the list of its parts is damaged")

    def read(self, kind, row=0, col=0):
        packing, at, stored, full, check = self.parts[kind, row, col]
        packed = self.data[at:at + stored]
        if len(packed) != stored or zlib.crc32(packed) != check:
            raise ValueError(f"{self.path}: the part {kind} {row} {col} is damaged")
        if packing == PLAIN:
            return packed
        if packing not in (DEFLATED, NUMBERS):
            raise ValueError(f"{self.path}: nobody knows how the part {kind} {row} {col} is packed")
        unpacker = zlib.decompressobj()
        data = unpacker.decompress(packed, full + 1)
        if len(data) != full or not unpacker.eof:
            raise ValueError(f"{self.path}: the part {kind} {row} {col} has the wrong size")
        if packing == DEFLATED:
            return data
        count, number, numbers = full // 4, 0, []
        for a, b, c, d in zip(*(data[i * count:(i + 1) * count] for i in range(4))):
            number = (number + (a | b << 8 | c << 16 | d << 24)) & 0xFFFFFFFF
            numbers.append(number)
        return struct.pack(f"<{count}I", *numbers)

    def replace(self, kind, data):
        """Puts the part and a new list at the end, and only then points to them."""
        packed = zlib.compress(data, 6)
        end = len(self.data)
        self.parts[kind, 0, 0] = (DEFLATED, end, len(packed), len(data), zlib.crc32(packed))
        lines = b"".join(LINE.pack(k.encode(), row, col, *part, 0) for (k, row, col), part in sorted(self.parts.items()))
        self.edition += 1
        slot = SLOT.pack(self.edition, end + len(packed), len(self.parts), zlib.crc32(lines), 0, 0)[:-4]
        with open(self.path, "r+b") as file:
            file.seek(end)
            file.write(packed + lines)
            file.flush()
            os.fsync(file.fileno())
            file.seek(SLOTS + self.edition % 2 * SLOT.size)
            file.write(slot + struct.pack("<I", zlib.crc32(slot)))
            file.flush()
            os.fsync(file.fileno())


def main():
    try:
        command, path, *more = sys.argv[1:]
        region = Region(path)
        if command == "show" and not more:
            info = json.loads(region.read("INFO"))
            print(json.dumps(info, indent=2, ensure_ascii=False))
            print(f"\n{len(region.data) / 1e6:.1f} MB, changed {region.edition - 1} times")
            sizes, counts = Counter(), Counter()
            for (kind, _, _), (_, _, stored, full, _) in region.parts.items():
                sizes[kind] += stored
                counts[kind] += 1
            for kind, size in sizes.most_common():
                print(f"  {kind}  {counts[kind]:5} parts  {size / 1e6:8.2f} MB")
            if ("LEVL", 0, 0) in region.parts:
                print("\n" + region.read("LEVL").decode())
        elif command == "landmarks" and not more:
            for mark in json.loads(region.read("LMRK"))["landmarks"]:
                print(f"{mark['id']:20} {mark['kind']:10} {mark['at'][0]:8.0f} {mark['at'][1]:8.0f}  {mark['name']}")
        elif command == "check" and not more:
            for key in region.parts:
                region.read(*key)
            print(f"All {len(region.parts)} parts are whole")
        elif command == "get-level" and len(more) == 1:
            with open(more[0], "xb") as file:
                file.write(region.read("LEVL"))
        elif command == "set-level" and len(more) == 1:
            with open(more[0], "rb") as file:
                region.replace("LEVL", file.read())
        elif command == "get" and len(more) == 4:
            with open(more[3], "xb") as file:
                file.write(region.read(more[0], int(more[1]), int(more[2])))
        elif command == "set-info" and len(more) == 2 and more[0] in ("author", "title") and (more[1] or more[0] == "author"):
            info = json.loads(region.read("INFO"))
            info[more[0]] = more[1]
            region.replace("INFO", json.dumps(info, indent=2, ensure_ascii=False).encode())
        else:
            raise IndexError
    except (IndexError, KeyError) as error:
        sys.exit(f"There is no part {error}" if isinstance(error, KeyError) else __doc__)
    except (OSError, ValueError, zlib.error) as error:
        sys.exit(str(error) if sys.argv[1:] else __doc__)


if __name__ == "__main__":
    main()
