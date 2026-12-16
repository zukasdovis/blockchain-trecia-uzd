// Naršyklei pasiekiami tik šie failai.
import { createServer } from "node:http";
import { readFile } from "node:fs/promises";

const files = new Map([
    ["/", "web/index.html"], ["/index.html", "web/index.html"], ["/app.js", "web/app.js"],
    ["/style.css", "web/style.css"], ["/tickets.js", "web/tickets.js"],
    ["/Tickets.json", "web/Tickets.json"],
    ["/contract.json", "web/contract.json"], ["/ethers.js", "node_modules/ethers/dist/ethers.umd.min.js"],
]);
const types = { js: "text/javascript", css: "text/css", html: "text/html", json: "application/json" };
createServer(async (req, res) => {
    const file = files.get(req.url.split("?")[0]);
    if (req.method !== "GET" || !file) return res.writeHead(404).end();
    try {
        const data = await readFile(new URL("../" + file, import.meta.url));
        res.writeHead(200, {
            "Content-Type": types[file.split(".").pop()] + "; charset=utf-8",
            "Cache-Control": "no-store", "X-Content-Type-Options": "nosniff",
            "Content-Security-Policy": "default-src 'self'; frame-ancestors 'none'; object-src 'none'",
        });
        res.end(data);
    } catch { res.writeHead(404).end(); }
}).listen(8080, "127.0.0.1", () => console.log("Pulsas · http://127.0.0.1:8080"));
