"""Runs CrossDeck's own converter in the page. worker.js calls build()."""

import contextlib
import io
import os

import fontconvert_sdcard as converter
import freetype

STYLES = ("regular", "bold", "italic", "bolditalic")


def _packed_glyph(slot, data_offset, code_point):
    # The original walks over every pixel in Python; ft.wasm has already packed
    # the glyph the same way.
    width, height, advance, left, top, packed = slot
    return converter.GlyphProps(
        width=width, height=height, advance_x=converter.fp4_from_ft16_16(advance),
        left=left, top=top, data_length=len(packed), data_offset=data_offset,
        code_point=code_point), packed


converter._pack_loaded_glyph = _packed_glyph


def presets():
    return ",".join(sorted(converter.INTERVAL_PRESETS))


def build(name, styles, fallback, intervals, sizes, autohint, progress):
    """Writes /out/<name>_<size>.cpfont for each size; returns their paths.

    styles: comma-separated names of the files in /in. progress(done, total) is
    called after each style of each size.
    """
    os.makedirs("/out", exist_ok=True)
    for old in os.listdir("/out"):
        os.unlink(f"/out/{old}")
    fonts = {STYLES.index(style): f"/in/{style}" for style in styles.split(",")}
    fallbacks = {style: "/in/fallback" for style in fonts} if fallback else {}
    sizes = [int(size) for size in sizes.split(",")]
    total, done = len(sizes) * len(fonts), 0

    rasterize = converter.rasterize_font_style

    def counted(*args, **kwargs):
        nonlocal done
        result = rasterize(*args, **kwargs)
        done += 1
        progress(done, total)
        return result

    log = io.StringIO()
    paths = []
    converter.rasterize_font_style = counted
    try:
        with contextlib.redirect_stderr(log):
            ranges = converter.resolve_intervals(intervals)
            for size in sizes:
                path = f"/out/{name}_{size}.cpfont"
                converter.generate_cpfont_multistyle(
                    fonts, size, ranges, path, force_autohint=autohint, fallback_style_fonts=fallbacks)
                freetype.close_all()
                paths.append(path)
    except SystemExit:
        errors = [line for line in log.getvalue().splitlines() if line.lower().startswith("error")]
        raise ValueError(errors[-1] if errors else "The font could not be converted.") from None
    finally:
        converter.rasterize_font_style = rasterize
        freetype.close_all()
    return ",".join(paths)
