import {mkdir, readFile, writeFile} from "node:fs/promises";
import {fileURLToPath} from "node:url";
import {join, dirname} from "node:path";
const root = dirname(fileURLToPath(import.meta.url));
const assets = {};
for (const url of ["/web/app.js", "/web/device.js", "/", "/web/style.css", "/web/index.html"]) {
    const name = url === "/" ? "index.html" : url.slice(5);
    assets[url] = await readFile(join(root, "../web", name), "utf8");
}
let source = "const webFiles=" + JSON.stringify(assets) + ";\n";
for (const name of ["zip.js", "packages.js", "accounts.js", "worker.js"]) {
    source += await readFile(join(root, name), "utf8");
}
const out = join(root, "dist/server");
await mkdir(out, {recursive: true});
await writeFile(join(out, "index.js"), source);
await writeFile(join(root, "../standalone/catalog.mjs"), source);
