// Shuttle in the browser driven by the computer's keys, in headless Chrome (the DevTools protocol; Node 22's own
// WebSocket, no packages): the demo's walk from the page's "Try this" list. Prints each step and PASS.
//
//   make web && node tools/hostrack/web/keys_test.mjs [work/web]
//
// It serves the folder and starts Chrome, each on a port the system picks (two runs at once don't meet).
import { spawn } from "node:child_process";
import http from "node:http";
import fs from "node:fs";
import path from "node:path";
import os from "node:os";

const dir = process.argv[2] || "work/web";
const types = { ".html": "text/html", ".js": "text/javascript", ".wasm": "application/wasm", ".img": "application/octet-stream" };
const server = http.createServer((q, r) => {
  const f = path.join(dir, decodeURIComponent(q.url.split("?")[0]).replace(/^\/$/, "/index.html"));
  fs.readFile(f, (e, b) => { if (e) { r.writeHead(404); r.end(); return; }
    r.writeHead(200, { "Content-Type": types[path.extname(f)] || "application/octet-stream" }); r.end(b); });
}).listen(0, "127.0.0.1");
await new Promise(r => server.on("listening", r));
const port = server.address().port;
const prof = fs.mkdtempSync(path.join(process.env.TMPDIR || os.tmpdir(), "keys-test-"));
const chrome = spawn("google-chrome", ["--headless=new", "--remote-debugging-port=0", `--user-data-dir=${prof}`,
  "--autoplay-policy=no-user-gesture-required", "--no-first-run", "about:blank"], { stdio: "ignore" });
const sleep = ms => new Promise(r => setTimeout(r, ms));
let ws, id = 0;
const waiting = {};
function cdp(method, params = {}) {
  return new Promise(res => { const n = ++id; waiting[n] = res; ws.send(JSON.stringify({ id: n, method, params })); });
}
async function text() {
  const r = await cdp("Runtime.evaluate", { expression: "document.getElementById('text').textContent" });
  return r.result.result.value || "";
}
const keyInfo = { Space: [" ", 32], Enter: ["Enter", 13], ShiftLeft: ["Shift", 16], Escape: ["Escape", 27] };
async function key(code, type) {
  const [k, vk] = keyInfo[code] || [code.replace(/^(Key|Digit)/, "").toLowerCase(), code.charCodeAt(code.length - 1)];
  await cdp("Input.dispatchKeyEvent", { type, code, key: k, windowsVirtualKeyCode: vk });
}
async function tap(code) { await key(code, "keyDown"); await sleep(60); await key(code, "keyUp"); await sleep(250); }
const fails = [];
function check(ok, what) { console.log((ok ? "ok   " : "FAIL ") + what); if (!ok) fails.push(what); }
async function waitFor(word, ms) {
  const end = Date.now() + ms;
  while (Date.now() < end) { const t = await text(); if (t.includes(word)) return t; await sleep(200); }
  return null;
}

try {
  let tabs = null;
  for (let i = 0; i < 75 && !tabs; i++) {   // (Chrome names its port in the profile's DevToolsActivePort)
    try {
      const dport = fs.readFileSync(path.join(prof, "DevToolsActivePort"), "utf8").split("\n")[0];
      tabs = await (await fetch(`http://127.0.0.1:${dport}/json`)).json();
    } catch { await sleep(200); }
  }
  ws = new WebSocket(tabs.find(t => t.type === "page").webSocketDebuggerUrl);
  await new Promise(r => ws.addEventListener("open", r));
  ws.addEventListener("message", m => { const d = JSON.parse(m.data); if (d.id && waiting[d.id]) { waiting[d.id](d); delete waiting[d.id]; } });
  await cdp("Emulation.setDeviceMetricsOverride", { width: 1280, height: 1000, deviceScaleFactor: 1, mobile: false });
  await cdp("Page.navigate", { url: `http://127.0.0.1:${port}/index.html?autostart` });
  let t = await waitFor("FaWi", 20000);
  check(!!t, "Faded Wire at start: " + (t || await text()).split("\n")[0]);
  await tap("Space");
  t = await waitFor("PLAY", 4000);
  check(!!t, "Space plays: " + (t || await text()).split("\n")[0]);
  await key("ShiftLeft", "keyDown"); await sleep(100); await tap("Enter"); await key("ShiftLeft", "keyUp"); await sleep(300);
  t = await text();
  check(/ set\b/.test(t.split("\n")[0]) || t.includes("SET") || t.includes("TYPE: songs"), "Shift + Enter: the set: " + t.split("\n")[0]);
  let found = null;
  // (either way round: the list's order is the disk's, and a demo added on one side moves it out of reach)
  for (let i = 0; i < 24 && !found; i++) {
    t = await text();
    if (t.includes("Static Basin")) found = t;
    else await tap(i < 12 ? "KeyI" : "Digit8");
  }
  check(!!found, "8 / i walk to Static Basin");
  await tap("Enter");
  t = await waitFor("ready", 8000);
  check(!!t, "Enter: built behind");
  await tap("Enter");
  // the cut lands on the grid; the title names the list's song at once, so wait for StBa's own
  // tempo (95): BACK while the cut still waits has nothing to go back to
  t = null;
  for (let i = 0; i < 150 && !t; i++) { const x = await text(); if (/^StBa 95\.0/.test(x)) t = x; else await sleep(200); }
  check(!!t, "Enter again: the cut: " + (await text()).split("\n")[0]);
  await key("ShiftLeft", "keyDown"); await sleep(100); await tap("Escape"); await key("ShiftLeft", "keyUp");
  // what the press said, once Shuttle has taken it (under load the page's audio, and with it the
  // Shuttle's clock, runs behind: read at once it was the screen from before the press)
  const said = ((await waitFor("at grid", 10000)) || await text()).split("\n").slice(-2).join(" ").trim();
  t = null;
  // (on the grid: two bars at 95 BPM in Shuttle's time, which under load is slower than the wall's)
  for (let i = 0; i < 150 && !t; i++) { const x = await text(); if (x.split("\n")[0].includes("FaWi")) t = x; else await sleep(200); }
  check(!!t, "Shift + Esc: back: " + (await text()).split("\n")[0] + " (the press: " + said + ")");
  if (!t) console.log("the screen's text:\n" + await text());
  const before = await text();
  await tap("Digit9"); await tap("Digit9"); await tap("KeyO");
  check((await text()) !== before, "9 / o turn encoder 1 (the text changed)");
  const shot = await cdp("Page.captureScreenshot", { format: "png" });   // (to look at: the labels' places)
  fs.writeFileSync(path.join(process.env.TMPDIR || os.tmpdir(), "web_keys.png"), Buffer.from(shot.result.data, "base64"));
  const labels = await cdp("Runtime.evaluate", { expression: "document.querySelectorAll('#panel text.hint').length" });
  check(labels.result.result.value >= 35, `labels on the panel: ${labels.result.result.value}`);
} catch (e) {
  check(false, "error: " + e.message);
}
console.log(fails.length ? "FAILED: " + fails.join("; ") : "PASS");
server.close();
await new Promise(r => { chrome.on("exit", r); chrome.kill(); });
try { fs.rmSync(prof, { recursive: true, force: true }); } catch { /* (Chrome's helpers may still be leaving) */ }
process.exit(fails.length ? 1 : 0);
