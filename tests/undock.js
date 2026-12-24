// Takes tools and programs off the bottom panel into windows of their own, and puts them back. Run it through tests/hidden.py.
const F = app.env('TANDEM_FIXTURE'), OUT = app.env('TANDEM_OUT'), lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const step = async (n, f) => { try { await f(); } catch (e) { ok(n, false, String(e.stack || e)); } };
const until = async (f, ms) => { for (let i = 0; i < (ms || 8000) / 40; i++) { if (f()) return true; await app.sleep(40); } return false; };
const T = (...a) => app.test('tools', ...a), con = (...a) => app.test('console', ...a), run = (n) => con().runs.filter(r => r.title === n)[0], out = (n) => T().out.filter(o => o.title === n)[0];
const py = (title, code) => app.run(['python', '-u', '-c', code], { title });
(async () => {
  app.test('show', 1500, 900); app.pane.go(F + '\\A'); await app.sleep(300);
  await step('tools', async () => {
    const shut = [], open = (title) => app.panel({ title, fields: [{ key: 'x', value: title }], rows: [{ cells: [{ key: 'r', value: 'row', tip: 'tip' }] }], close: () => shut.push(title) });
    const a = open('One'), b = open('Two'), c = open('Three'); let t;
    b.set('x', 'typed'); T('undock', 'Two'); t = T(); ok('a tool leaves the bar', t.tabs.join() === 'One,Three' && t.front === 'Three' && t.up && out('Two').inside && out('Two').shown, t);
    ok('with what was typed in it', b.values.x === 'typed' && b.seen, b.values); b.set('x', 'more'); b.status('Still here'); ok('and still listens', b.values.x === 'more');
    T('undock', 'Three'); ok('the one beside it comes into view', T().front === 'One', T()); T('undock', 'One'); t = T(); ok('the panel goes with the last one', !t.up && !t.tabs.length && t.out.length === 3, t);
    ok('they do not cover each other exactly', new Set(t.out.map(o => o.at.slice(0, 2).join())).size === 3, t.out);
    app.test('snap', OUT + '\\undock-main.png');
    T('dock', 'Two'); t = T(); ok('and back', t.tabs.join() === 'Two' && t.front === 'Two' && t.up && b.values.x === 'more', t);
    T('x', 'One'); await app.sleep(100); ok('closing its window closes the tool', shut.join() === 'One' && T().out.length === 1 && a.values.x === undefined, [shut, T()]);
    app.act('bottom'); ok('hiding the panel leaves it', !T().up && c.seen && out('Three').shown, T());
    T('move', 'Three', 111, 122, 700, 400); await app.sleep(50); T('x', 'Three'); await app.sleep(100); ok('closed', !T().out.length);
    const d = open('Three'); ok('opens where it was', out('Three') && out('Three').at.join() === '111,122,700,400', T()); d.set('x', 'old');
    const e = open('Three'); ok('opening it again starts it afresh in the same window', T().out.length === 1 && e.values.x === 'Three' && out('Three').at.join() === '111,122,700,400' && out('Three').inside, T());
    T('dock', 'Three'); e.close(); const g = open('Three'); ok('and in the panel once put back there', !T().out.length && T().front === 'Three', T()); g.close(); b.close();
    const h = open('Drag'); h.status('drag me'); await app.sleep(200); T('drag', 'Drag'); ok('dragging a tab off the bar', out('Drag') && !T().tabs.length, T()); h.close(); ok('all gone', !T().out.length && !T().up, T());
  });
  await step('git', async () => {
    app.test('command', 'Git'); await app.sleep(300); T('drag', 'Git'); ok('a tab with a short name can be dragged too', !!out('Git'), T()); T('dock', 'Git'); T('close', 'Git');
    for (const [n, f] of [['Git', 'git'], ['Find files', 'find']]) { app.test('command', n); T('undock', n); T('move', n, 60, 60, 1100, 560); await app.sleep(700); T('snap', n, OUT + '\\undock-' + f + '.png'); T('x', n); await app.sleep(100); }
    app.test('command', 'Find files'); ok('commands open them there', out('Find files') && !T().tabs.length, T()); T('dock', 'Find files'); T('close', 'Find files');
  });
  await step('dropping', async () => {
    const e = app.panel({ title: 'Stays', fields: [{ key: 'x' }] }), d = app.panel({ title: 'Dropped', fields: [{ key: 'x', value: 'kept' }] }); d.set('x', 'typed'); T('undock', 'Dropped'); T('move', 'Dropped', 30, 40, 600, 300);
    ok('no light away from the panel', T('carry', 'Dropped', 500, 200) === false); await app.sleep(100); ok('nor docked there', out('Dropped'), T()); T('move', 'Dropped', 30, 40, 600, 300);
    ok('the panel lights up', T('carry', 'Dropped', 500, 800) === true); await app.sleep(100); ok('and takes it', !out('Dropped') && T().front === 'Dropped' && T().up && d.values.x === 'typed', T());
    T('undock', 'Dropped'); ok('it leaves again to where it was', out('Dropped').at.join() === '30,40,600,300', T()); e.close(); ok('no panel left', !T().up, T());
    ok('then the bottom of the window will do', T('carry', 'Dropped', 500, 840) === true); await app.sleep(100); ok('and opens the panel', T().up && T().front === 'Dropped', T()); d.close();
  });
  await step('programs', async () => {
    const talk = 'import sys\nprint("name?")\nfor l in sys.stdin: print("hello", l.strip())';
    const a = py('A', talk), b = py('B', talk); await until(() => /name/.test(con().text));
    ok('both run', con().runs.length === 2 && con().title === 'B', con()); con('undock'); let c = con(); ok('one leaves, the other stays', run('B').out && c.title === 'A' && c.open && !run('A').out, c);
    con('type', 'docked\r'); con('send', 'B', 'loose\r'); ok('each hears its own keys', await until(() => /hello docked/.test(con().text) && /hello loose/.test(run('B').text)) && !/loose/.test(con().text), [con().text, run('B').text]);
    ok('its window says how it is', /B .*running/.test(run('B').caption), run('B').caption);
    const w = run('A').cols; con('size', 'B', 600, 300); ok('it fits its own window', await until(() => run('B').cols < 100) && run('A').cols === w, [run('A').cols, run('B').cols]); await app.sleep(200); con('snapout', 'B', OUT + '\\undock-program.png');
    con('undock'); ok('the panel goes with the last program', !T().up && run('A').out, T()); con('dock', 'A'); c = con(); ok('and comes back with it', c.open && c.title === 'A' && /hello docked/.test(c.text), c);
    await py('C', 'print("quick")'); ok('new ones start in the panel', con().title === 'C' && !run('C').out, con());
    con('undock'); ok('a finished one can leave', run('C').out && /done/.test(run('C').caption), run('C')); con('finished'); ok('and is left out of Close finished', !!run('C')); con('x', 'C'); ok('closing its window drops it', await until(() => !run('C')), con().runs);
    con('x', 'B'); ok('closing one that runs stops it', await until(() => !run('B')) && (await b).stopped, con().runs); ok('the other goes on', con().live && con().title === 'A', con()); con('stop'); await a; con('close'); ok('nothing left', !con().runs.length, con());
  });
  lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(OUT + '\\undock.txt', lines.join('\n')); app.test('quit');
})();
