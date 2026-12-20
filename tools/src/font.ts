// Westwood font files (.FNT) as used by Tiberian Dawn (same layout as common/font.cpp).
//
// Header (little endian): u16 length, u8 compress, u8 blocks, u16 infoOffset,
// u16 offsetBlock, u16 widthBlock, u16 dataBlock, u16 heightBlock, u16 unknown,
// u8 pad, u8 charCount-1, u8 maxHeight, u8 maxWidth.
// Per char: data offset (u16), width (u8), and (u16) low byte = first drawn row,
// high byte = number of drawn rows. Pixel data is 4 bits per pixel, low nibble first,
// ceil(width/2) bytes per row.

export interface Glyph {
  width: number;
  /** maxHeight * width nibble values, 0 = background. */
  pixels: Uint8Array;
}

export interface Font {
  name: string;
  maxHeight: number;
  maxWidth: number;
  glyphs: Glyph[];
}

export function decodeFont(name: string, buf: Buffer): Font {
  const offsetBlock = buf.readUInt16LE(6);
  const widthBlock = buf.readUInt16LE(8);
  const heightBlock = buf.readUInt16LE(12);
  const count = buf[17] + 1;
  const maxHeight = buf[18];
  const maxWidth = buf[19];
  const glyphs: Glyph[] = [];
  for (let c = 0; c < count; c++) {
    const width = buf[widthBlock + c];
    const data = buf.readUInt16LE(offsetBlock + c * 2);
    const lle = buf.readUInt16LE(heightBlock + c * 2);
    const ypos = lle & 0xff;
    const lines = lle >> 8;
    const pixels = new Uint8Array(maxHeight * width);
    const rowBytes = (width + 1) >> 1;
    for (let r = 0; r < lines && ypos + r < maxHeight; r++) {
      for (let x = 0; x < width; x++) {
        const b = buf[data + r * rowBytes + (x >> 1)];
        pixels[(ypos + r) * width + x] = x & 1 ? b >> 4 : b & 0x0f;
      }
    }
    glyphs.push({ width, pixels });
  }
  return { name, maxHeight, maxWidth, glyphs };
}

/** Character code in the fonts (DOS code page 437) for a JavaScript character. */
const CP437: Record<string, number> = { "å": 0x86, "ä": 0x84, "ö": 0x94, "Å": 0x8f, "Ä": 0x8e, "Ö": 0x99, "é": 0x82, "ü": 0x81 };
export const charCode = (ch: string) => CP437[ch] ?? ch.charCodeAt(0);

/** Width in pixels of a string, with xspace added after every char (as Buffer_Print). */
export function textWidth(font: Font, text: string, xspace: number): number {
  let w = 0;
  for (const ch of text) w += (font.glyphs[charCode(ch)]?.width ?? 0) + xspace;
  return w;
}

/**
 * Draws text into an 8-bit image. xlat maps the font's 4-bit values to palette
 * indices; a result of 0 is transparent (as ColorXlat in the game).
 */
export function drawText(
  img: Uint8Array,
  imgW: number,
  imgH: number,
  font: Font,
  text: string,
  x: number,
  y: number,
  xlat: ArrayLike<number>,
  xspace: number,
): number {
  for (const ch of text) {
    const g = font.glyphs[charCode(ch)];
    if (!g) continue;
    for (let r = 0; r < font.maxHeight; r++) {
      const yy = y + r;
      if (yy < 0 || yy >= imgH) continue;
      for (let c = 0; c < g.width; c++) {
        const xx = x + c;
        const v = xlat[g.pixels[r * g.width + c]];
        if (v && xx >= 0 && xx < imgW) img[yy * imgW + xx] = v;
      }
    }
    x += g.width + xspace;
  }
  return x;
}
