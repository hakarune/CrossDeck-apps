/* FreeType for the font page (docs/fonts): opens a font, says which glyph a
 * character has, and draws it the way CrossDeck's fontconvert_sdcard.py does,
 * as 2 bits per pixel. build.py compiles it to docs/fonts/ft.wasm. */
#include <ft2build.h>
#include FT_FREETYPE_H
#include <stdlib.h>

#define EXPORT(name) __attribute__((export_name(#name)))

static FT_Library library;

/* What the last cp_load drew: width, height, linearHoriAdvance, left, top, packed bytes. */
static int32_t result[6];
static uint8_t* packed;
static size_t packed_capacity;

EXPORT(cp_alloc) void* cp_alloc(size_t size) { return malloc(size); }
EXPORT(cp_free) void cp_free(void* p) { free(p); }
EXPORT(cp_result) int32_t* cp_result(void) { return result; }
EXPORT(cp_packed) uint8_t* cp_packed(void) { return packed; }

/* The font's bytes must stay where they are until cp_close. 0 when it is no font. */
EXPORT(cp_open) FT_Face cp_open(const uint8_t* data, long size) {
  FT_Face face = NULL;
  if (!library && FT_Init_FreeType(&library)) return NULL;
  return FT_New_Memory_Face(library, data, size, 0, &face) ? NULL : face;
}
EXPORT(cp_close) void cp_close(FT_Face face) { FT_Done_Face(face); }

EXPORT(cp_size) int cp_size(FT_Face face, int width, int height, int xdpi, int ydpi) {
  return FT_Set_Char_Size(face, width, height, xdpi, ydpi);
}
EXPORT(cp_metric) long cp_metric(FT_Face face, int which) {
  const FT_Size_Metrics* m = &face->size->metrics;
  return which == 0 ? m->height : which == 1 ? m->ascender : m->descender;
}
EXPORT(cp_index) unsigned cp_index(FT_Face face, unsigned long code_point) {
  return FT_Get_Char_Index(face, code_point);
}

EXPORT(cp_load) int cp_load(FT_Face face, unsigned glyph, int flags) {
  int error = FT_Load_Glyph(face, glyph, flags);
  if (error) return error;
  const FT_GlyphSlot slot = face->glyph;
  const FT_Bitmap* bitmap = &slot->bitmap;
  if (bitmap->width && bitmap->rows && bitmap->pixel_mode != FT_PIXEL_MODE_GRAY) return -1;
  const size_t pixels = (size_t)bitmap->width * bitmap->rows;
  const size_t bytes = (pixels + 3) / 4;
  if (bytes > packed_capacity) {
    free(packed);
    packed = malloc(bytes);
    packed_capacity = packed ? bytes : 0;
    if (!packed) return -2;
  }
  size_t at = 0;
  uint8_t px = 0;
  const int stride = bitmap->pitch < 0 ? -bitmap->pitch : bitmap->pitch;
  for (unsigned y = 0; y < bitmap->rows; y++) {
    const uint8_t* row = bitmap->buffer + (size_t)(bitmap->pitch >= 0 ? y : bitmap->rows - 1 - y) * stride;
    for (unsigned x = 0; x < bitmap->width; x++, at++) {
      px = (uint8_t)((px << 2) | (row[x] >> 6));
      if (at % 4 == 3) packed[at / 4] = px, px = 0;
    }
  }
  if (at % 4) packed[at / 4] = (uint8_t)(px << ((4 - at % 4) * 2));
  result[0] = (int32_t)bitmap->width;
  result[1] = (int32_t)bitmap->rows;
  result[2] = (int32_t)slot->linearHoriAdvance;
  result[3] = slot->bitmap_left;
  result[4] = slot->bitmap_top;
  result[5] = (int32_t)bytes;
  return 0;
}
