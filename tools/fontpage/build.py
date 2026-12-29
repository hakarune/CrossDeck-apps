"""Compiles ft.c and FreeType to docs/fonts/ft.wasm.

    python tools/fontpage/build.py <CrossDeck folder> <zig program>

FreeType is the copy in CrossDeck's freeink-sdk. Zig (0.17.1 was used) is only
the C compiler; `pip install ziglang` has it.
"""
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
OUT = HERE.parent.parent / "docs" / "fonts" / "ft.wasm"
SOURCES = """base/ftsystem.c base/ftinit.c base/ftdebug.c base/ftbase.c base/ftbitmap.c base/ftmm.c
sfnt/sfnt.c truetype/truetype.c cff/cff.c psaux/psaux.c pshinter/pshinter.c psnames/psnames.c
smooth/smooth.c autofit/autofit.c gzip/ftgzip.c""".split()


def main():
    crossdeck, zig = Path(sys.argv[1]), sys.argv[2]
    freetype = crossdeck / "freeink-sdk/libs/font/FreeInkFont/third_party/freetype"
    subprocess.run([
        zig, "cc", "-target", "wasm32-wasi", "-mexec-model=reactor", "-Oz", "-s",
        # FreeType leaves a broken table or a crowded letter with longjmp.
        "-mexception-handling", "-mllvm", "-wasm-enable-sjlj",
        str(Path(zig).parent / "lib/libc/wasi/libc-top-half/musl/src/setjmp/wasm32/rt.c"),
        str(HERE / "longjmp_tag.s"),
        "-I", str(freetype / "include"),
        "-DFT2_BUILD_LIBRARY", "-DFREEINK_FONT_ENABLE_CFF=1", "-DFREEINK_FONT_ENABLE_PSNAMES=1",
        "-DFREEINK_FONT_ENABLE_AUTOHINT=1", "-DFREEINK_FONT_ENABLE_NATIVE_HINTING=1",
        str(HERE / "ft.c"), *(str(freetype / "src" / name) for name in SOURCES), "-o", str(OUT),
    ], check=True)
    print(OUT.name, OUT.stat().st_size, "bytes")


if __name__ == "__main__":
    main()
