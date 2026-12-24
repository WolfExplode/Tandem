// The docks: any tab in any of them, collapsing, remembering, and what counts as the active folder. Run it through tests/hidden.py.
const F = app.env('TANDEM_FIXTURE'), OUT = app.env('TANDEM_OUT'), lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const step = async (n, f) => { try { await f(); } catch (e) { ok(n, false, String(e.stack || e)); } app.writeText(OUT + '\\docks.txt', lines.concat('stopped after ' + n).join('\n')); };
const D = (...a) => app.test('docks', ...a), tabs = (d) => D()[d].tabs.join(), shot = (n) => app.test('grab', OUT + '\\docks-' + n + '.png'), T = (...a) => app.test('tools', ...a);
const until = async (f, ms) => { for (let i = 0; i < (ms || 6000) / 40; i++) { if (f()) return true; await app.sleep(40); } return false; };
const settle = () => app.sleep(300), mid = (r) => [(r[0] + r[2]) >> 1, (r[1] + r[3]) >> 1];
const B = OUT + '\\docks\\B';
(async () => {
  app.mkdir(B); app.writeText(B + '\\one.txt', '1');
  app.test('show', 1500, 900); app.pane.go(F + '\\A'); app.other.go(F + '\\Big'); await settle();
  await step('own apps', async () => {
    let d = D(); ok('only the middle at first', d.middle.up && d.middle2.up && !d.left.up && !d.right.up && !d.bottom.up, d);
    app.act('tree'); app.act('detail'); await settle(); d = D(); ok('the tree opens left and the details right', d.left.tabs.join() === 'Folders' && d.right.tabs.join() === 'Details' && d.left.open && d.right.open, d);
    ok('the middle gives way', d.middle.r[0] > d.left.r[2] - 1 && d.middle2.r[2] <= d.right.r[0], d); app.pane.select([app.pane.items[0].name]); await settle(); shot('sides');
    D('shut', 'right'); d = D(); ok('a side collapses to a rail', d.right.up && !d.right.open && d.right.r[2] - d.right.r[0] < 50, d.right); const px = (d.right.r[2] - d.right.r[0]) / 30, W = d.right.r[2], near = (n) => Math.abs(D().right.size - n) < 6; await settle(); shot('rail');
    app.act('detail'); d = D(); ok('its app opens it again', d.right.open, d.right);
    D('edge', 'right', W - 400 * px); ok('its edge resizes it', near(400), D().right); D('edge', 'right', W - 10); ok('dragged shut it leaves the rail', !D().right.open && D().right.up, D().right); D('edge', 'right', W - 300 * px); ok('and out again', D().right.open && near(300), D().right);
    D('usual', 'right'); ok('the usual width', D().right.size === 280); app.act('right'); ok('hidden', !D().right.up && tabs('right') === 'Details'); app.act('right'); ok('and back', D().right.open);
    app.act('detail'); d = D(); ok('closing its only tab closes a dock', !d.right.up && !d.right.tabs.length, d.right);
  });
  await step('moving apps', async () => {
    app.act('detail'); app.test('command', 'Git'); await settle(); ok('Git opens at the bottom', tabs('bottom') === 'Git', D());
    D('move', 'bottom', 0, 'right'); await settle(); let d = D(); ok('it moves beside the details', d.right.tabs.join() === 'Details,Git' && d.right.cur === 1 && !d.bottom.up, d); shot('git-right');
    T('close', 'Git'); app.test('command', 'Git'); await settle(); ok('and opens there from now on', tabs('right') === 'Details,Git' && D().right.cur === 1, D());
    D('move', 'right', 1, 'middle'); await settle(); d = D(); ok('it goes among the folders', d.middle.tabs.length === 2 && d.middle.tabs[1] === 'Git' && d.middle.cur === 1, d); shot('git-middle');
    ok('the active folder stays the same', app.pane.path === F + '\\A' && d.act === 'middle' && app.other.path === F + '\\Big', [app.pane.path, d.act]); ok('addons only see folders as tabs', app.pane.tabs.length === 1, app.pane.tabs);
    app.pane.go(F + '\\Big'); await settle(); ok('going somewhere brings the folder back', D().middle.cur === 0 && app.pane.path === F + '\\Big', D().middle); app.pane.go(F + '\\A'); await settle();
    D('close', 'middle', 0); ok('the last folder in the middle stays', D().middle.tabs.length === 2, D().middle);
    D('drag', 'middle', 1, 700, D().middle.r[3] - 10); await settle(); ok('dragged to the bottom edge it opens the dock there', tabs('bottom') === 'Git' && D().bottom.open, D());
    D('drag', 'bottom', 0, ...mid(D().right.r)); await settle(); ok('dragged onto a dock it joins it', tabs('right') === 'Details,Git', D());
    D('drag', 'right', 1, -80, 300); await settle(); ok('dragged out of the window it gets its own', T().out.length === 1 && tabs('right') === 'Details', [T(), D()]);
    T('dock', 'Git', 'bottom'); await settle(); ok('and back', tabs('bottom') === 'Git', D()); T('close', 'Git');
  });
  await step('folders anywhere', async () => {
    app.pane.go(B, { newTab: true }); await settle(); let d = D(); ok('two folders', d.middle.tabs.length === 2, d.middle);
    D('move', 'middle', 1, 'right'); await settle(); d = D(); ok('a folder moves to the side', d.right.tabs.join() === 'Details,B' && d.act === 'right' && app.pane.path === B, d); shot('folder-side');
    ok('the other pane is the folder used before', app.other.path === F + '\\A' && d.other === 'middle' && app.other.shown, [app.other.path, d.other]);
    ok('it lists its files', app.pane.items.map(i => i.name).join() === 'one.txt', app.pane.items.length); app.act('newtab'); await settle(); ok('new tabs open beside it', D().right.tabs.length === 3, D().right); app.act('closetab');
    D('pick', 'right', 0); await settle(); ok('behind an app it is still the active one', app.pane.path === B, app.pane.path);
    app.act('right'); ok('hiding the dock hands over to the folder before', D().act === 'middle' && app.pane.path === F + '\\A', D()); app.act('right');
    D('pick', 'right', 1); await settle(); app.act('closetab'); await settle(); ok('outside the middle every folder can close', tabs('right') === 'Details' && D().act !== 'right', D()); app.act('reopen');
  });
  await step('groups', async () => {
    app.pane.tabs = [{ path: F + '\\A', current: true }, { path: B }]; await settle(); const m = D().act;
    const p = app.panel({ title: 'Mine', dock: 'right', icon: '\uE734', fields: [{ key: 'x', value: 'kept' }] }); p.set('x', 'typed'); await settle(); ok('an addon asks for its dock', /Mine/.test(tabs('right')), D());
    ok('a tool knows the active folder', p.folder === app.pane.path, p.folder); const k = D().right.tabs.indexOf('Mine'); D('move', 'right', k, m); await settle();
    D('group', m, [1, 2], 'Work'); await settle(); ok('a tool and a folder make a group', app.test('group')[0].here === 2, app.test('group')); shot('group');
    ok('in it, the tool follows the folder of the group', p.folder === B && app.pane.path === F + '\\A', [p.folder, app.pane.path]); const told = []; app.on('active', (x) => told.push(x)); D('pick', m, 0); await settle(); ok('addons hear when another tab is picked', told.pop() === F + '\\A', told);
    app.test('group', 'move', app.test('group')[0].id, 0, 'bottom'); await settle(); ok('the group moves as one', D().bottom.tabs.join() === 'B,Mine' && app.test('group').length === 1 && p.values.x === 'typed', [D().bottom, app.test('group')]);
    app.test('group', 'close', app.test('group')[0].id); await settle(); ok('and closes as one', p.values.x === undefined && !D().bottom.up, D().bottom);
    let e = ''; try { app.panel({ title: 'No', dock: 'top' }); } catch (x) { e = String(x.message || x); } ok('a dock that does not exist is refused', /no dock called/.test(e), e);
  });
  await step('programs', async () => {
    await app.run(['cmd', '/c', 'echo hello there'], { title: 'Say' }); let d = D(); ok('programs open at the bottom', /Say/.test(d.bottom.tabs.join()) && d.bottom.open, d); D('move', 'bottom', 0, 'left'); await settle(); d = D();
    ok('and can move', /Say/.test(d.left.tabs.join()) && !d.bottom.up, d); await until(() => app.test('console').runs[0].cols < 60); ok('fitting the space', app.test('console').runs[0].cols < 60, app.test('console').runs[0].cols); shot('console-left');
    await app.run(['cmd', '/c', 'echo again'], { title: 'More' }); ok('new ones still open at the bottom', /More/.test(tabs('bottom')), D()); app.test('console', 'finished'); ok('all closed', !/Say|More/.test(tabs('left') + tabs('bottom')), D());
  });
  await step('one pane', async () => {
    app.act('dual'); let d = D(); ok('one middle dock', d.middle.up !== d.middle2.up, d); app.act('dual'); ok('and two', D().middle.up && D().middle2.up);
  });
  await step('session', async () => {
    app.test('command', 'Git'); D('move', D().bottom.tabs.includes('Git') ? 'bottom' : 'middle', D().bottom.tabs.indexOf('Git'), 'right'); await settle(); const s = app.test('session'); ok('what is where is saved', s.panes.length === 5 && s.panes[3].tabs.some(t => t.app === 'git|Git') && s.panes[2].tabs.some(t => t.app === '|tree') && s.tools.some(t => t.key === 'git|Git'), s.panes);
  });
  lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(OUT + '\\docks.txt', lines.join('\n')); app.test('quit');
})();
