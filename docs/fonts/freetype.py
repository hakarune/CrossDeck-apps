"""The part of freetype-py that CrossDeck's fontconvert_sdcard.py uses, on top of
ft.wasm. worker.js puts the JavaScript side in the module `ftwasm`."""

import ftwasm

FT_LOAD_RENDER = 0x4
FT_LOAD_FORCE_AUTOHINT = 0x20


class _Metrics:
    def __init__(self, handle):
        self.height = ftwasm.metric(handle, 0)
        self.ascender = ftwasm.metric(handle, 1)
        self.descender = ftwasm.metric(handle, 2)


class Face:
    def __init__(self, path):
        with open(path, "rb") as font:
            self._handle = ftwasm.open(font.read())
        if not self._handle:
            raise ValueError("This file is not a font that can be read.")

    def set_char_size(self, width, height, hres, vres):
        ftwasm.setSize(self._handle, width, height, hres, vres)
        self.size = _Metrics(self._handle)

    def get_char_index(self, code_point):
        return ftwasm.index(self._handle, code_point)

    def load_glyph(self, glyph_index, flags):
        error = ftwasm.load(self._handle, glyph_index, flags)
        if error:
            raise ValueError(f"Glyph {glyph_index} of this font cannot be drawn (error {error}).")

    @property
    def glyph(self):
        """What load_glyph drew last: width, height, linearHoriAdvance, left, top, packed bytes."""
        numbers = ftwasm.numbers().to_py()
        return (*numbers[:5], ftwasm.packed().to_bytes() if numbers[5] else b"")


def close_all():
    ftwasm.closeAll()
