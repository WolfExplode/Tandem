// Pictures of assets: materials on a ball, and files that an addon makes the picture for. Run it through tests/hidden.py.
const R = app.env('TANDEM_FIXTURE') + '\\Balls', OUT = app.env('TANDEM_OUT'), lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const step = async (n, f) => { try { await f(); } catch (e) { ok(n, false, String(e.stack || e)); } };
const until = async (f, ms) => { for (let i = 0; i < (ms || 8000) / 50; i++) { if (f()) return true; await app.sleep(50); } return false; };
const at = (label) => app.pane.items.map(i => i.label || i.name).indexOf(label), pic = async (label, px) => { let t = null; await until(() => (t = app.test('thumb', at(label), px))); return t || { middle: [], corner: [] }; };
(async () => {
  app.test('show', 1500, 900); app.pane.go(R); await until(() => app.pane.items.length > 5);
  await step('balls', async () => {
    app.test('command', 'Show this folder as assets'); await until(() => at('Plain') >= 0);
    let t = await pic('Plain'); ok('a material is a ball', t.w === 128 && t.h === 128 && t.corner[3] === 0 && t.middle[3] === 255, t); ok('in its color', t.middle[1] > t.middle[0] + 40 && t.middle[1] > t.middle[2] + 30, t.middle);
    const s = await pic('Steel'); ok('a packed picture says it is metal', s.corner[3] === 0 && s.middle[3] === 255, s);
    t = await pic('Shape'); ok('one without color is gray', t.corner[3] === 0 && Math.abs(t.middle[0] - t.middle[2]) < 12, t);
    t = await pic('Sheet'); ok('a sheet of parts stays flat', t.corner[3] === 255 && t.corner[0] < 20, t);
    ok('any size', (await pic('Plain', 300)).w === 300); await app.sleep(300); app.test('grab', OUT + '\\pictures.png');
  });
  await step('made by an addon', async () => {
    const asked = []; let fail = true;
    app.pictures({ types: ['.abc'], make: async (path, to) => { asked.push(path); if (fail) { app.writeText(to, ''); return; } await app.convertImage(R + '\\Plain_Color.png', to); } });
    let t = await pic('thing', 90); ok('it is asked once', asked.length === 1 && asked[0] === R + '\\thing.abc', asked); ok('one that fails has its icon', t.w > 0, t); await app.sleep(200); await pic('thing', 91); ok('and is not tried again', asked.length === 1, asked);
    fail = false; app.writeText(R + '\\thing.abc', 'changed'); await until(() => app.pane.items[at('thing')].size === 7, 9000); t = null; ok('a changed file is', await until(() => { t = app.test('thumb', at('thing'), 90); return t && t.middle[1] > 120 && t.middle[0] < 80; }), [t, asked]);
  });
  lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(OUT + '\\pictures.txt', lines.join('\n')); app.test('quit');
})();
