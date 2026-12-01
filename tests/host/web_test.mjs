// Shuttle in the browser (make web: work/web/shuttle.js, disk.img, demo.txt) under node: it boots from the
// disk image, a chord from the keys sounds, TYPE + OK on FX A loads an effect, the screen
// is drawn.   node tests/host/web_test.mjs work/web
import fs from 'fs';
import path from 'path';
const dir = path.resolve(process.argv[2]);
const Shuttle = (await import(dir + '/shuttle.js')).default;
const Rack = Shuttle;
const m = await Rack();
const fail = s => { console.log('FAIL: web: ' + s); process.exit(1); };
const img = fs.readFileSync(dir + '/disk.img');
m.HEAPU8.set(img, m._web_disk_buf(img.length));
m._web_boot();
const out = m._malloc(16 * 128 * 4), text = r => m.UTF8ToString(m._web_text(r));
const rms = blocks => {
  let s = 0, n = 0;
  for (let b = 0; b < blocks; b += 16) {
    m._web_render(out, 16);
    for (const x of m.HEAPF32.subarray(out >> 2, (out >> 2) + 16 * 128)) s += x * x, n++;
  }
  return Math.sqrt(s / n);
};
rms(64);
if (!/[0-9]+ modules in |\/voice room /.test(text(14))) fail('modules: ' + text(14));
// the demo songs a first visit gets (songs/demo), Faded Wire the one it starts with
const demo = fs.readFileSync(dir + '/demo.txt', 'utf8');
for (const [id, name] of [['DE000001', 'Faded Wire'], ['DE000002', 'Static Basin'], ['DE000003', 'Mellow Quartz']])
  if (!demo.includes('== 1:/SHUTTLE/DATA/PATCH/' + id + '.CFG\nF 2\nN ' + name + '\n')) fail('demo.txt: no ' + name + ' as ' + id);
if (!/== 1:\/SHUTTLE\/DATA\/SHUTTLE.CFG\nF 2\nN Faded Wire\nI DE000001\n/.test(demo)) fail('demo.txt: SHUTTLE.CFG does not start with Faded Wire');
for (const k of [0, 16, 32]) m._web_event(1, k, 0);          // EV_KEY_DOWN: C E G
const level = rms(256);
if (level < 0.01) fail('chord rms ' + level);
m._web_event(3, 12, 0), rms(16), m._web_event(4, 12, 0), rms(16);   // INSERT, button 4
m._web_event(5, 0, 1), rms(16);                                    // TYPE +1
m._web_event(3, 11, 0), rms(16), m._web_event(4, 11, 0), rms(64);  // OK (the web's id 11: physical UP, msdk/ui.h)
if (!/^>INSERT\s+\w/.test(text(4).trim()) || /INSERT\s+-/.test(text(4))) fail('INSERT: ' + text(4));
if (m._web_lcd_writes() < 10000) fail('screen: ' + m._web_lcd_writes() + ' writes');

// KEEP: the song given a name and saved; its files as text (localStorage's) onto a fresh one's disk: it starts with it
const fx = text(4).trim().split(/\s+/)[1];
m._web_event(3, 2, 0), rms(400), m._web_event(4, 2, 0), rms(64);   // KEEP held 0.4 s (the web's id 2: PLUS)
if (!/^saved /.test(text(14))) fail('KEEP: not saved: ' + text(14));
const files = m.UTF8ToString(m._web_files());
if (!/== 1:\/SHUTTLE\/DATA\/PATCH\/[0-9A-F]{8}\.CFG/.test(files) || !files.includes('== 1:/SHUTTLE/DATA/SHUTTLE.CFG')) fail('files: ' + files.split('\n').filter(l => l.startsWith('==')).join(' '));
const m2 = await Rack();
m2.HEAPU8.set(img, m2._web_disk_buf(img.length));
const n = m2.lengthBytesUTF8(files) + 1, q = m2._malloc(n);
m2.stringToUTF8(files, q, n);
const put = m2._web_put_files(q);
m2._web_boot();
const out2 = m2._malloc(16 * 128 * 4);
for (let b = 0; b < 8; b++) m2._web_render(out2, 16);
const t2 = m2.UTF8ToString(m2._web_text(4));
if (put < 2 || !t2.includes(fx)) fail(`files back: ${put} written, FX A '${t2.trim()}' not ${fx}`);
if (m2.UTF8ToString(m2._web_files()) !== files) fail('files differ after the round trip');
console.log(`PASS: web: Shuttle in the browser boots, three demos, plays (rms ${level.toFixed(3)}), loads ${fx} on FX A, draws; ` +
            `its saved files (${put}) start a fresh one with the same patch`);
