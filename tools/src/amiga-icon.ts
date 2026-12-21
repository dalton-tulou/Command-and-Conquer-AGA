/**
 * Writes Amiga icons (.info, the OS 1.3-3.1 DiskObject format) for the game: a tool
 * icon for the game (CONQUER) with its tool types, or a project icon that starts it.
 *
 * The game's picture is read from ref/icon/conquer-icon.png (gitignored, not ours to commit):
 * a palette PNG in the 4 Workbench 3.x colours (grey 170,170,170, black, white, blue
 * 102,136,187), or in the 8 MagicWB colours (those and 123,123,123, 175,175,175, 170,144,124,
 * 255,169,151), any size; a transparent colour becomes the background grey (pen 0). Without
 * the file a small 4-colour "C&C" drawn here is used. An icon with MagicWB pens gets 3 planes.
 */
import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";
import { readPalettePng } from "./png.js";

const WB_DISKMAGIC = 0xe310;
const WBTOOL = 3;
const WBPROJECT = 4;
const NO_ICON_POSITION = 0x80000000;

/* 5x7 letters for the picture, '#' = colour 1 (black on the standard palette). */
const glyphs: Record<string, string[]> = {
  C: [" ### ", "#   #", "#    ", "#    ", "#    ", "#   #", " ### "],
  "&": [" ##  ", "#  # ", "#  # ", " ##  ", "# # #", "#  # ", " ## #"],
};

function picture(width: number, height: number): Uint8Array {
  const pixels = new Uint8Array(width * height); // colour 0: grey
  for (let x = 0; x < width; x++) {
    pixels[x] = 2; // white top and left edge, black bottom and right
    pixels[(height - 1) * width + x] = 1;
  }
  for (let y = 0; y < height; y++) {
    pixels[y * width] = 2;
    pixels[y * width + width - 1] = 1;
  }
  const text = "C&C";
  const scaleX = 2;
  const textW = text.length * 6 * scaleX - scaleX;
  let ox = Math.floor((width - textW) / 2);
  const oy = Math.floor((height - 7) / 2);
  for (const ch of text) {
    const g = glyphs[ch];
    for (let y = 0; y < 7; y++) {
      for (let x = 0; x < 5; x++) {
        if (g[y][x] === "#") {
          for (let s = 0; s < scaleX; s++) pixels[(oy + y) * width + ox + x * scaleX + s] = 1;
        }
      }
    }
    ox += 6 * scaleX;
  }
  return pixels;
}

function planes(pixels: Uint8Array, width: number, height: number, depth: number): Buffer {
  const words = Math.ceil(width / 16);
  const out = Buffer.alloc(depth * height * words * 2);
  for (let p = 0; p < depth; p++) {
    for (let y = 0; y < height; y++) {
      for (let x = 0; x < width; x++) {
        if (pixels[y * width + x] & (1 << p)) {
          const at = (p * height + y) * words * 2 + (x >> 3);
          out[at] |= 0x80 >> (x & 7);
        }
      }
    }
  }
  return out;
}

export interface IconPicture {
  width: number;
  height: number;
  /** Pens 0-3, or 0-7 with MagicWB, one byte per pixel. */
  pixels: Uint8Array;
}

/** Workbench 3.x pens 0-3, then the MagicWB pens 4-7. */
const WB_PENS: [number, number, number][] = [
  [170, 170, 170],
  [0, 0, 0],
  [255, 255, 255],
  [102, 136, 187],
  [123, 123, 123],
  [175, 175, 175],
  [170, 144, 124],
  [255, 169, 151],
];

/** A palette PNG in the Workbench or MagicWB colours as pens; throws on any other colour. */
export function iconPictureFromPng(file: string): IconPicture {
  const png = readPalettePng(fs.readFileSync(file));
  const map = png.palette.map(([r, g, b], i) => {
    if (png.alpha[i] !== undefined && png.alpha[i] < 128) return 0;
    const pen = WB_PENS.findIndex(([pr, pg, pb]) => pr === r && pg === g && pb === b);
    if (pen < 0) throw new Error(`${file}: colour ${r},${g},${b} is not one of the 8 MagicWB colours`);
    return pen;
  });
  const pixels = new Uint8Array(png.pixels.length);
  for (let i = 0; i < pixels.length; i++) pixels[i] = map[png.pixels[i]];
  return { width: png.width, height: png.height, pixels };
}

export interface IconOptions {
  type: "tool" | "project";
  /** The picture; the drawn "C&C" when missing. */
  picture?: IconPicture;
  /** Project icons: the program that opens the project. */
  defaultTool?: string;
  toolTypes: string[];
  stackSize?: number;
}

export function amigaIcon(o: IconOptions): Buffer {
  const width = o.picture?.width ?? 40;
  const height = o.picture?.height ?? 20;
  const pixels = o.picture?.pixels ?? picture(width, height);
  const depth = pixels.some((p) => p > 3) ? 3 : 2;

  const d = Buffer.alloc(78);
  d.writeUInt16BE(WB_DISKMAGIC, 0);
  d.writeUInt16BE(1, 2); // WB_DISKVERSION
  // struct Gadget at 4 (44 bytes)
  d.writeUInt32BE(0, 4); // NextGadget
  d.writeInt16BE(0, 8); // LeftEdge
  d.writeInt16BE(0, 10); // TopEdge
  d.writeInt16BE(width, 12);
  d.writeInt16BE(height, 14);
  d.writeUInt16BE(0x0004, 16); // GFLG_GADGIMAGE | GFLG_GADGHCOMP
  d.writeUInt16BE(0x0003, 18); // GACT_RELVERIFY | GACT_IMMEDIATE
  d.writeUInt16BE(0x0001, 20); // GTYP_BOOLGADGET
  d.writeUInt32BE(1, 22); // GadgetRender: an image follows
  d.writeUInt32BE(0, 26); // SelectRender: none (complemented)
  d.writeUInt32BE(0, 30); // GadgetText
  d.writeUInt32BE(0, 34); // MutualExclude
  d.writeUInt32BE(0, 38); // SpecialInfo
  d.writeUInt16BE(0, 42); // GadgetID
  d.writeUInt32BE(1, 44); // UserData: WB_DISKREVISION 1
  d.writeUInt8(o.type === "tool" ? WBTOOL : WBPROJECT, 48);
  d.writeUInt8(0, 49);
  d.writeUInt32BE(o.defaultTool ? 1 : 0, 50); // DefaultTool
  d.writeUInt32BE(o.toolTypes.length ? 1 : 0, 54); // ToolTypes
  d.writeUInt32BE(NO_ICON_POSITION, 58);
  d.writeUInt32BE(NO_ICON_POSITION, 62);
  d.writeUInt32BE(0, 66); // DrawerData
  d.writeUInt32BE(0, 70); // ToolWindow
  d.writeUInt32BE(o.stackSize ?? 8192, 74);

  // struct Image (20 bytes) and its planes
  const img = Buffer.alloc(20);
  img.writeInt16BE(0, 0);
  img.writeInt16BE(0, 2);
  img.writeInt16BE(width, 4);
  img.writeInt16BE(height, 6);
  img.writeInt16BE(depth, 8);
  img.writeUInt32BE(1, 10); // ImageData
  img.writeUInt8((1 << depth) - 1, 14); // PlanePick
  img.writeUInt8(0, 15); // PlaneOnOff
  img.writeUInt32BE(0, 16); // NextImage
  const data = planes(pixels, width, height, depth);

  const str = (s: string) => {
    const b = Buffer.alloc(4 + s.length + 1);
    b.writeUInt32BE(s.length + 1, 0);
    b.write(s, 4, "latin1");
    return b;
  };
  const parts = [d, img, data];
  if (o.defaultTool) parts.push(str(o.defaultTool));
  if (o.toolTypes.length) {
    const count = Buffer.alloc(4);
    count.writeUInt32BE((o.toolTypes.length + 1) * 4, 0);
    parts.push(count, ...o.toolTypes.map(str));
  }
  return Buffer.concat(parts);
}

export const gameIconPng = path.join(path.dirname(fileURLToPath(import.meta.url)), "../../ref/icon/conquer-icon.png");

/**
 * The C&C logo from the title screen (TITLE.CPS) in the MagicWB colours, made by
 * logo-icon.ts --magicwb; the installer page's package uses it.
 */
export const logoIconPng = path.join(path.dirname(fileURLToPath(import.meta.url)), "../../ref/icon/conquer-logo-200x100-magicwb.png");

/**
 * The icon shipped with the game: the tool type DISPLAY=PAL by default (or NTSC), the other
 * mode as the commented-out choice. The picture is png (gameIconPng by default) if it exists.
 */
export function gameIcon(png = gameIconPng, display: "PAL" | "NTSC" = "PAL"): Buffer {
  const picture = fs.existsSync(png) ? iconPictureFromPng(png) : undefined;
  const other = display === "PAL" ? "NTSC" : "PAL";
  return amigaIcon({ type: "tool", picture, toolTypes: [`DISPLAY=${display}`, `(DISPLAY=${other})`] });
}
