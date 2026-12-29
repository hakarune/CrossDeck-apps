// Reads .cpfont files to show them as the reader does, and packs files in a zip.

/** The styles in a .cpfont file, by number: 0 regular, 1 bold, 2 italic, 3 bold italic. */
export function readCpfont(bytes) {
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  if (new TextDecoder().decode(bytes.subarray(0, 6)) !== "CPFONT" || view.getUint16(8, true) !== 4) {
    throw new Error("Not a .cpfont file of version 4.");
  }
  const styles = {};
  for (let i = 0; i < view.getUint8(12); i++) {
    const toc = 32 + i * 32;
    const u16 = (at) => view.getUint16(toc + at, true);
    const u32 = (at) => view.getUint32(toc + at, true);
    const intervalCount = u32(4), glyphCount = u32(8);
    const leftCount = u16(17), rightCount = u16(19);
    const leftClasses = view.getUint8(toc + 21), rightClasses = view.getUint8(toc + 22);
    const intervals = u32(24);
    const glyphs = intervals + intervalCount * 12;
    const left = glyphs + glyphCount * 16;
    const right = left + leftCount * 3;
    const matrix = right + rightCount * 3;
    const bitmaps = matrix + leftClasses * rightClasses + view.getUint8(toc + 23) * 8;
    const classes = (at, count) => {
      const map = new Map();
      for (let k = 0; k < count; k++) map.set(view.getUint16(at + k * 3, true), view.getUint8(at + k * 3 + 2));
      return map;
    };
    const leftOf = classes(left, leftCount), rightOf = classes(right, rightCount);
    styles[view.getUint8(toc)] = {
      intervalCount,
      glyphCount,
      lineHeight: view.getUint8(toc + 12),
      ascender: view.getInt16(toc + 13, true),
      glyph(codePoint) {
        for (let low = 0, high = intervalCount - 1; low <= high;) {
          const middle = (low + high) >> 1, at = intervals + middle * 12;
          if (codePoint < view.getUint32(at, true)) high = middle - 1;
          else if (codePoint > view.getUint32(at + 4, true)) low = middle + 1;
          else {
            const g = glyphs + (view.getUint32(at + 8, true) + codePoint - view.getUint32(at, true)) * 16;
            return {
              width: view.getUint8(g), height: view.getUint8(g + 1), advance: view.getUint16(g + 2, true),
              left: view.getInt16(g + 4, true), top: view.getInt16(g + 6, true),
              bits: bitmaps + view.getUint32(g + 12, true),
            };
          }
        }
        return null;
      },
      kerning(a, b) {
        const row = leftOf.get(a), column = rightOf.get(b);
        return row && column ? view.getInt8(matrix + (row - 1) * rightClasses + column - 1) : 0;
      },
      bytes,
    };
  }
  return styles;
}

// Spaces, words, and single characters of the scripts that break anywhere.
const WORDS = /\s+|[\u3000-\u30ff\u3400-\u9fff\uf900-\ufaff\uff00-\uffef]|[^\s\u3000-\u30ff\u3400-\u9fff\uf900-\ufaff\uff00-\uffef]+/g;

const SHADES = [255, 170, 85, 0]; // the four greys of the screen

/** Draws text on the canvas as a page of the reader, and returns the characters the font lacks. */
export function drawPage(canvas, font, text, margin = 24) {
  const context = canvas.getContext("2d");
  const image = context.createImageData(canvas.width, canvas.height);
  image.data.fill(255);
  const missing = new Set();
  const glyphOf = (char) => {
    const code = char.codePointAt(0);
    const glyph = font.glyph(code);
    if (!glyph) missing.add(char);
    return glyph ?? font.glyph(0xfffd);
  };
  const walk = (word, x, y) => {
    let previous = null;
    for (const char of word) {
      const glyph = glyphOf(char);
      if (!glyph) continue;
      const code = char.codePointAt(0);
      if (previous) x += (previous.advance + font.kerning(previous.code, code) + 8) >> 4;
      if (y !== undefined) stamp(glyph, x, y);
      previous = { advance: glyph.advance, code };
    }
    return previous ? x + ((previous.advance + 8) >> 4) : x;
  };
  const stamp = (glyph, x, y) => {
    for (let i = 0; i < glyph.width * glyph.height; i++) {
      const shade = (font.bytes[glyph.bits + (i >> 2)] >> (6 - (i & 3) * 2)) & 3;
      if (!shade) continue;
      const px = x + glyph.left + (i % glyph.width), py = y - glyph.top + Math.floor(i / glyph.width);
      if (px < 0 || py < 0 || px >= canvas.width || py >= canvas.height) continue;
      image.data.fill(SHADES[shade], (py * canvas.width + px) * 4, (py * canvas.width + px) * 4 + 3);
    }
  };
  const space = ((font.glyph(32)?.advance ?? 128) + 8) >> 4;
  let y = margin + font.ascender;
  for (const paragraph of text.split("\n")) {
    let x = margin;
    for (const word of paragraph.match(WORDS) ?? []) {
      if (/^\s/.test(word)) {
        x += space;
        continue;
      }
      if (x > margin && walk(word, x) > canvas.width - margin) x = margin, y += font.lineHeight;
      if (y > canvas.height - margin) break;
      x = walk(word, x, y);
    }
    y += font.lineHeight;
  }
  context.putImageData(image, 0, 0);
  return [...missing];
}

const CRC = Uint32Array.from({ length: 256 }, (_, n) => {
  for (let k = 0; k < 8; k++) n = n & 1 ? 0xedb88320 ^ (n >>> 1) : n >>> 1;
  return n;
});

/** A zip, without compression, of [{ name, bytes }]. */
export function zip(files) {
  const parts = [], directory = [];
  const now = new Date();
  const time = (now.getHours() << 11) | (now.getMinutes() << 5) | (now.getSeconds() >> 1);
  const date = ((now.getFullYear() - 1980) << 9) | ((now.getMonth() + 1) << 5) | now.getDate();
  let offset = 0;
  for (const { name, bytes } of files) {
    let crc = -1;
    for (const byte of bytes) crc = CRC[(crc ^ byte) & 255] ^ (crc >>> 8);
    const path = new TextEncoder().encode(name);
    const common = new DataView(new ArrayBuffer(26));
    [[0, 20], [6, time], [8, date], [22, path.length]].forEach(([at, value]) => common.setUint16(at, value, true));
    [[10, ~crc >>> 0], [14, bytes.length], [18, bytes.length]].forEach(([at, value]) => common.setUint32(at, value, true));
    const head = Uint8Array.of(0x50, 0x4b, 3, 4);
    parts.push(head, common, path, bytes);
    const tail = new DataView(new ArrayBuffer(14));
    tail.setUint32(10, offset, true);
    directory.push(Uint8Array.of(0x50, 0x4b, 1, 2, 20, 0), common, tail, path);
    offset += 30 + path.length + bytes.length;
  }
  const size = directory.reduce((sum, part) => sum + part.byteLength, 0);
  const end = new DataView(new ArrayBuffer(22));
  end.setUint32(0, 0x06054b50, true);
  end.setUint16(8, files.length, true);
  end.setUint16(10, files.length, true);
  end.setUint32(12, size, true);
  end.setUint32(16, offset, true);
  return new Blob([...parts, ...directory, end], { type: "application/zip" });
}
