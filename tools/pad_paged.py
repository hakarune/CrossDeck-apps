#!/usr/bin/env python3
"""Makes a paged app's code part big enough that no reader with 128 KB for an
app reads all of it into memory.

    python tools/pad_paged.py build/<app>/app.bin

Up to CrossDeck 1.6.0, a reader that finds a paged app's code and memory under
128 KB together takes them both at once, and an X4 never has that much free, so
the app does not open. The zeros added here make it read pages instead.
"""

import struct
import sys

PAGED = 0x40000001
CAP = 128 * 1024

path = sys.argv[1]
image = open(path, "rb").read()
_, mem, _, kind, ram, code = struct.unpack("<6I", image[:24])
if kind == PAGED and mem + code <= CAP:
    more = CAP - mem - code + 1024 & ~3
    start = (ram + 1023) // 1024 * 1024
    image = image[:start + code] + bytes(more)
    image = image[:20] + struct.pack("<I", code + more) + image[24:]
    open(path, "wb").write(image)
