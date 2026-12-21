// Minimal static server for tools/out, or the directory given (local previews only).
import { createServer } from "node:http";
import { readFile } from "node:fs/promises";
import { join, normalize, extname, resolve } from "node:path";
import { fileURLToPath } from "node:url";

const root = process.argv[2] ? resolve(process.argv[2]) : join(fileURLToPath(new URL(".", import.meta.url)), "out");
const port = Number(process.env.PORT ?? 5180);
const types = { ".html": "text/html; charset=utf-8", ".png": "image/png", ".js": "text/javascript", ".json": "application/json", ".wasm": "application/wasm" };

createServer(async (req, res) => {
  const path = normalize(decodeURIComponent((req.url ?? "/").split("?")[0])).replace(/^(\.\.[/\\])+/, "");
  /* A folder's index.html, as GitHub Pages serves it (redalert/ on the installer site). */
  const file = join(root, path === "/" ? (process.argv[2] ? "index.html" : "palette-banks.html") : path.endsWith("/") ? path + "index.html" : path);
  if (!file.startsWith(root)) {
    res.writeHead(403).end();
    return;
  }
  try {
    const body = await readFile(file);
    res.writeHead(200, { "content-type": types[extname(file)] ?? "application/octet-stream" }).end(body);
  } catch {
    res.writeHead(404).end("not found");
  }
}).listen(port, "127.0.0.1", () => console.log(`serving ${root} on http://127.0.0.1:${port}`));
