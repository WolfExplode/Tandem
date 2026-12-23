// Tests tab groups, the toolbars, history, flat view, This PC and the shelf without showing a window.
const F = app.env('TANDEM_FIXTURE'), OUT = app.env('TANDEM_OUT'), R = F + '\\Bars', A = R + '\\one', B = R + '\\two';
const lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const step = async (n, f) => { try { await f(); } catch (e) { ok(n, false, String(e.stack || e)); } };
const state = () => app.test('state'), snap = n => app.test('snap', OUT + '\\' + n + '.png'), where = () => { snap('bars'); return app.test('where'); };
const settle = async ms => { for (let i = 0; i < 200; i++) { await app.sleep(40); if (!state().loading) break; } await app.sleep(ms || 60); };
const leaf = p => p.slice(p.lastIndexOf('\\') + 1), tabs = () => app.pane.tabs.map(t => leaf(t.path) + (t.group ? ':' + t.group.name : '')).join(' ');
const mid = r => [(r[0] + r[2]) / 2 | 0, (r[1] + r[3]) / 2 | 0], names = () => app.pane.items.map(i => i.name).join();
const items = b => app.test('bars')[b].items, labels = b => app.test('where').buttons.filter(x => x.bar === b).map(x => x.label).join();
const dirs = ['a', 'b', 'c', 'd', 'e'].map(n => R + '\\' + n);
(async () => {
  app.mkdir(dirs.concat([A + '\\deep\\deeper', A + '\\hollow', B]));
  app.writeText(A + '\\top.txt', 'x'); app.writeText(A + '\\deep\\mid.txt', 'xx'); app.writeText(A + '\\deep\\deeper\\low.txt', 'xxx');
  await settle(200);
  await step('tab groups', async () => {
    app.pane.tabs = dirs.map((p, i) => ({ path: p, current: i === 0 })); await settle();
    let g = app.test('group', 'new', [1, 3], 'Work'); ok('grouped tabs come together', tabs() === 'a b:Work d:Work c e', tabs());
    app.test('group', 'add', [0], g[0].id); ok('a tab joins at the end', tabs() === 'b:Work d:Work a:Work c e', tabs());
    app.test('group', 'leave', [0]); ok('a tab leaves the group', tabs() === 'd:Work a:Work b c e', tabs());
    ok('the tab on show stays on show', app.pane.path === dirs[0], app.pane.path);
    app.test('group', 'fold', g[0].id, true); await settle(); ok('folding moves to another tab', app.pane.path === dirs[1] && app.test('group')[0].shut, app.pane.path);
    app.test('group', 'next'); app.test('group', 'next'); app.test('group', 'next'); await settle(); ok('Ctrl+Tab skips folded tabs', app.pane.path === dirs[1], app.pane.path);
    let w = where(); ok('folded tabs are not drawn', w.tabs[0].filter(r => r[2] > r[0]).length === 3 && w.strip[0].filter(s => s.tab < 0).length === 1, w.strip[0]);
    app.test('mouse', ...mid(w.strip[0][0].r), ...mid(w.strip[0][0].r)); ok('a click on the label unfolds it', !app.test('group')[0].shut, app.test('group'));
    const kept = app.pane.tabs; app.pane.tabs = [{ path: B }]; ok('closing every tab closes the group', app.test('group').length === 0, app.test('group'));
    app.pane.tabs = kept; await settle(); ok('saved tabs bring their group back', tabs() === 'd:Work a:Work b c e' && app.test('group').length === 1, tabs());
    app.pane.go(dirs[0]); app.act('newtab'); await settle(); ok('Ctrl+T opens at the end in no group', app.pane.tabs.length === 6 && !app.pane.tabs[5].group && app.pane.tabs[5].current, tabs());
    app.act('closetab'); await settle(); app.act('reopen'); await settle(); ok('a closed tab comes back', app.pane.tabs.length === 6, tabs()); app.act('closetab'); await settle();
  });
  await step('selecting tabs', async () => {
    app.pane.tabs = dirs.map((p, i) => ({ path: p, current: i === 1 })); await settle();
    const click = (i, keys) => { const m = mid(where().tabs[0][i]); app.test('mouse', ...m, ...m, false, false, keys); }, picked = () => where().strip[0].filter(s => s.picked).map(s => s.tab).join();
    click(3, 4); ok('Shift+click selects the tabs in between', picked() === '1,2,3' && app.pane.path === dirs[1], [picked(), app.pane.path]);
    click(0, 4); ok('another Shift+click selects from the same tab', picked() === '0,1', picked());
    click(3, 8); ok('Ctrl+click adds a tab', picked() === '0,1,3', picked());
    click(4, 4); ok('Shift+click goes on from the Ctrl+clicked tab', picked() === '3,4', picked());
    click(2, 0); await settle(); ok('a plain click selects none', picked() === '' && app.pane.path === dirs[2], picked());
    click(4, 4); ok('and Shift+click starts from the clicked tab', picked() === '2,3,4', picked()); click(0, 0); await settle();
    const g = app.test('group', 'new', [1, 2], 'Fold'); app.test('group', 'fold', g[0].id, true); await settle();
    click(3, 4); ok('tabs folded away are left out', picked() === '0,3', picked()); click(0, 0); await settle();
  });
  await step('tabs to a window or the other pane', async () => {
    app.pane.tabs = dirs.map((p, i) => ({ path: p, current: i === 0, lock: i === 2 })); app.other.tabs = [{ path: B }]; await settle();
    const w = app.test('group', 'window', [1, 2]); await settle(); ok('tabs move to a new window', tabs() === 'a d e' && /--window/.test(w) && w.includes('one') === false && /Bars/.test(w), [tabs(), w]);
    app.test('group', 'across', [1]); await settle(); ok('a tab moves to the other pane', state().act === 1 && tabs() === 'two d' && app.other.tabs.length === 2, tabs());
    app.pane.tabs = [{ path: B }]; await settle(); app.test('group', 'across', [0]); await settle(); ok('the only tab stays and a copy goes', app.other.tabs.length === 1 && app.pane.path === B && state().act === 0, tabs());
  });
  await step('dragging tabs', async () => {
    app.pane.tabs = dirs.map((p, i) => ({ path: p, current: i === 0 })); await settle(); const id = app.test('group', 'new', [1, 2], 'Work')[0].id; await settle();
    let s = where().strip[0]; const at = n => s.filter(x => x.tab === n)[0].r;  // a [Work b c] d e
    app.test('mouse', ...mid(at(3)), mid(at(1))[0] + 20, mid(at(1))[1]); ok('a tab dropped between two of a group joins it', tabs() === 'a b:Work d:Work c:Work e', tabs());
    s = where().strip[0]; app.test('mouse', ...mid(at(2)), s[s.length - 1].r[2] + 60, mid(at(2))[1]); ok('dragged past the end it leaves', tabs() === 'a b:Work c:Work e d', tabs());
    s = where().strip[0]; app.test('mouse', ...mid(at(1)), 4, mid(at(1))[1]); ok('dragged to the front it leaves too', tabs() === 'b a c:Work e d', tabs());
    app.test('group', 'add', [1], app.test('group')[0].id); s = where().strip[0]; const chip = s.filter(x => x.tab < 0)[0];
    app.test('mouse', ...mid(chip.r), s[s.length - 1].r[2] + 40, mid(chip.r)[1]); ok('dragging the label takes the whole group', tabs() === 'b e d c:Work a:Work', tabs());
    app.other.tabs = [{ path: B }]; await settle(); app.test('group', 'move', app.test('group')[0].id, 1); await settle();
    ok('a group moves to the other pane', state().act === 1 && tabs() === 'two c:Work a:Work' && app.other.tabs.length === 3, tabs()); app.test('group', 'close', app.test('group')[0].id); await settle(); ok('close a group', tabs() === 'two' && !app.test('group').length, tabs());
  });
  await step('toolbars', async () => {
    app.pane.go(A); await settle(); let w = where();
    ok('the usual toolbars', items(0).length === 13 && items(1)[0].path === '' && w.search[2] > 0, labels(1));
    const b = w.buttons.filter(x => x.bar === 1), start = b.length, x = b[1].r[0] + 1, y = mid(b[1].r)[1];
    app.test('bars', 'drop', [A, A + '\\top.txt'], x, y); ok('dropped items become bookmarks at that spot', items(1).length === start + 2 && items(1)[1].path === A && items(1)[2].path === A + '\\top.txt', items(1).slice(0, 4));
    app.pane.go(B); await settle(); app.test('bars', 'press', 1, 1); await settle(); ok('a bookmark opens its folder', app.pane.path === A, app.pane.path);
    const n = app.pane.tabs.length; app.test('bars', 'press', 1, 1, true); await settle(); ok('Ctrl+click opens a tab', app.pane.tabs.length === n + 1, tabs());
    w = where(); let p = w.buttons.filter(q => q.bar === 1); app.test('mouse', ...mid(p[1].r), p[3].r[2] - 2, y); ok('bookmarks move by dragging', items(1)[3].path === A, items(1).slice(0, 5));
    app.settings.set('lockBars', true); w = where(); p = w.buttons.filter(q => q.bar === 1); app.test('mouse', ...mid(p[3].r), p[1].r[0] + 1, y); await settle(); ok('locked toolbars stay put', items(1)[3].path === A, items(1).slice(0, 5)); app.settings.set('lockBars', false);
    p = where().buttons.filter(q => q.bar === 1); app.test('mouse', ...mid(p[3].r), 600, 500); ok('a bookmark let go elsewhere stays', items(1)[3].path === A, items(1).length);
    app.test('bars', 'custom', true); w = where(); const m = w.buttons.filter(q => q.bar === 0); app.test('mouse', ...mid(m[1].r), m[0].r[0] + 1, mid(m[1].r)[1]); ok('any button moves while customizing', items(0)[0].id === 'thumbs', items(0).slice(0, 3));
    p = where().buttons.filter(q => q.bar === 1); app.test('mouse', ...mid(p[3].r), 600, 500); ok('and goes when dragged off', items(1).every(i => i.path !== A), items(1).length);
    app.test('bars', 'undo'); ok('which can be undone', items(1)[3].path === A, items(1).length); app.test('bars', 'custom', false);
    const bars = app.settings.get('bars'); bars[1].items = [{ type: 'folder', name: 'Mine', items: [] }, { type: 'run', name: 'Try', command: 'tool.exe -a {files} "{folder}\\x"' }, { type: 'act', id: 'dual', show: 'icon' }]; app.settings.set('bars', bars);
    w = where(); p = w.buttons.filter(q => q.bar === 1); ok('an addon can set the toolbars', labels(1) === 'Mine,Try,Two panes', labels(1));
    app.test('bars', 'drop', [B], ...mid(p[0].r)); ok('dropping on a drop-down puts it inside', items(1)[0].items[0].path === B && items(1).length === 3, items(1));
    app.pane.select(['top.txt']); ok('a program button fills in the files', app.test('bars', 'command', 1, 1).join('|') === ['tool.exe', '-a', A + '\\top.txt', A + '\\x'].join('|'), app.test('bars', 'command', 1, 1));
    app.pane.select([]); ok('and says when none are selected', /Select/.test(app.test('bars', 'command', 1, 1)), app.test('bars', 'command', 1, 1));
    const id = app.test('group', 'new', [0], 'Trip')[0].id; app.test('group', 'save', id); app.test('group', 'close', id); await settle(); ok('a group saved to the toolbar', items(1)[3].type === 'tabs' && items(1)[3].tabs.length === 1, items(1)[3]);
    app.test('bars', 'press', 1, 3); await settle(); ok('opens again from there', app.test('group')[0].name === 'Trip', app.test('group')); app.test('bars', 'press', 1, 3); await settle(); ok('but only once', app.test('group').length === 1, app.test('group'));
    bars[1].items = [{ type: 'act', id: 'preview' }, { type: 'act', id: 'up' }]; app.settings.set('bars', bars); ok('a button for a command that is gone is left out', items(1).length === 1, items(1));
    app.settings.set('bars', null); app.pane.go(A + '\\deep'); await settle(); w = where(); p = w.buttons.filter(q => q.bar === 1);
    let says = app.test('bars', 'ole', [B], p[2].r[0] + 1, y); ok('drag a folder to the toolbar', items(1)[2].path === B && says === 'Add to Bookmarks', [says, items(1).slice(0, 4)]);
    p = where().buttons.filter(q => q.bar === 1); says = app.test('bars', 'ole', [A + '\\top.txt'], ...mid(p[2].r), true); await app.sleep(800); ok('drag a file onto a bookmark to copy it there', app.exists(B + '\\top.txt') && app.exists(A + '\\top.txt') && says === 'Into two', [says, app.list(B).map(i => i.name)]);
    w = where(); const up = w.crumbs.filter(c => c.path === B || c.path === A)[0]; app.writeText(A + '\\deep\\lift.txt', 'x'); app.test('bars', 'ole', [A + '\\deep\\lift.txt'], ...mid(up.r)); await app.sleep(800); ok('drag a file onto the path to move it up', app.exists(A + '\\lift.txt') && !app.exists(A + '\\deep\\lift.txt'), up);
    await app.trash([A + '\\lift.txt', B + '\\top.txt']);
    app.settings.set('bars', null); ok('the usual ones come back', items(0).length === 13, items(0).length);
  });
  await step('history and crumbs', async () => {
    app.pane.tabs = [{ path: A }]; app.pane.go(A + '\\deep\\deeper'); await settle(); app.pane.go(A); await settle(); ok('the deeper path stays within reach', state().deep === A + '\\deep\\deeper', state().deep);
    app.pane.go(B); await settle(); ok('until going elsewhere', state().deep === B, state().deep);
    ok('folders are remembered, newest first', app.test('history')[0] === B && app.test('history')[1] === A, app.test('history').slice(0, 3));
    app.act('history'); await settle(); ok('the history page', state().title === 'History' && state().heads[0].startsWith('Today=') && app.pane.items[0].path === B, [state().title, state().heads]);
    ok('with the time of each visit', state().shownCols.join() === 'Name,Location,Modified', state().shownCols);
    app.pane.filter = 'deeper'; ok('it can be searched by path', names() === 'deeper', names()); app.pane.filter = '';
    app.pane.select([B]); app.act('trash'); await settle(200); ok('Delete only forgets, it never deletes', app.exists(B) && app.test('history').indexOf(B) < 0, app.test('history').slice(0, 3));
    app.act('history'); await settle(); ok('and back', app.pane.path === B && state().title === 'two', state().title);
    app.act('pc'); await settle(400); const pc = state(); ok('This PC groups drives by kind', pc.heads.length > 0 && /drives=|locations=/.test(pc.heads[0]) && pc.shownCols.join() === 'Name,Size,Type,Free space,Percent full,File system', [pc.heads, pc.shownCols]);
    app.pane.view = 'group:none'; await settle(); ok('or lists them plainly', state().heads.length === 0, state().heads); app.pane.view = 'group:Type'; app.act('back'); await settle(); ok('back from This PC', app.pane.path === B, app.pane.path);
  });
  await step('flat view', async () => {
    app.pane.go(A); await settle(); app.pane.view = 'flat-grouped'; await settle(); ok('grouped by folder, in browsing order', names() === 'deep,deeper,low.txt,mid.txt,hollow,top.txt', names());
    app.pane.view = 'flat'; await settle(); ok('mixed shows where things are', state().shownCols[1] === 'Location' && app.pane.items.length === 6, [state().shownCols, names()]);
    app.writeText(A + '\\deep\\new.txt', 'n'); await app.sleep(1200); await settle(); ok('it notices new files further down', /new\.txt/.test(names()), names());
    app.act('flat'); await settle(); ok('Ctrl+B turns it off', app.pane.items.length === 3, names()); app.act('flat'); await settle(); ok('and back on as it was', state().flat === 2, state().flat);
    app.pane.go(B); await settle(); app.act('back'); await settle(); ok('Back returns to the flat view', state().flat === 2 && app.pane.items.length === 7, [state().flat, names()]);
    app.other.go(B); await settle(); app.pane.select([A + '\\deep\\mid.txt', A + '\\deep\\deeper\\low.txt']); app.test('command', 'Copy to the other pane, keeping folders'); await app.sleep(900); ok('copy keeping folders', app.exists(B + '\\deep\\mid.txt') && app.exists(B + '\\deep\\deeper\\low.txt'), app.list(B).map(i => i.name)); app.act('undo'); await app.sleep(700); ok('undone', !app.exists(B + '\\deep\\mid.txt'), app.list(B).map(i => i.name));
    app.pane.view = 'flat-off'; await settle();
  });
  await step('folders opened in place', async () => {
    const arrow = n => app.test('click', ...mid(app.test('where').arrows.filter(a => a.name === n)[0].r));
    for (const v of ['details', 'thumbs', 'list']) {
      app.pane.go(B); app.pane.go(A); await settle(); app.pane.view = v; arrow('deep'); await settle(); ok('the arrow opens a folder in place (' + v + ')', names() === 'deep,deeper,mid.txt,new.txt,hollow,top.txt', names());
      arrow('deeper'); await settle(); ok('and one inside it (' + v + ')', names() === 'deep,deeper,low.txt,mid.txt,new.txt,hollow,top.txt', names()); arrow('deep'); await settle(); ok('and closes it (' + v + ')', names() === 'deep,hollow,top.txt', names());
    }
    app.pane.view = 'group:Type'; await settle(); const before = state().heads.join(); arrow('deep'); await settle(); ok('also under headings', state().heads.join() === before && names().startsWith('deep,'), [before, state().heads, names()]); arrow('deep'); app.pane.view = 'group:none'; app.pane.view = 'details'; await settle();
  });
  await step('shelf', async () => {
    app.pane.select(['top.txt']); app.test('command', 'Put on the shelf'); app.pane.go(A + '\\deep'); await settle(); app.pane.select(['mid.txt']); app.test('command', 'Put on the shelf'); app.test('command', 'Show the shelf'); await settle(); ok('the shelf gathers files from several folders', names().split(',').sort().join() === 'mid.txt,top.txt', names());
    app.pane.go(dirs[4]); await settle(); app.test('command', 'Copy the shelf here'); await app.sleep(900); await settle(); ok('and copies them together', names() === 'mid.txt,top.txt', names()); app.test('command', 'Empty the shelf');
    app.pane.go(A); await settle(); app.pane.select(['top.txt']); app.test('key', 32); ok('Space turns the selection off', !app.pane.selected.length, app.pane.selected);
  });
  await step('right-click menu', async () => {
    app.pane.go(A); await settle(); app.pane.select(['deep']); const on = app.test('shellmenu'); app.pane.select(['top.txt']); const file = app.test('shellmenu'); app.pane.select([]); const blank = app.test('shellmenu');
    ok('programs add their entries', on.length > 3 && file.length > 3 && blank.length > 1, [on, file, blank]);
    ok('and do not take it for a drag and drop', !on.concat(file, blank).some(s => /^&?drop /i.test(s)), on.concat(file, blank));  // Link Shell Extension did, where it is installed
    app.log('link tool: ' + on.filter(s => /link source/i.test(s)));
  });
  await step('docking to a side', async () => {
    const was = app.settings.get('bars', null), act = id => ({ type: 'act', id, show: 'icon' }), ids = () => items(0).map(x => x.id || x.type).join(), at = i => where().buttons.filter(q => q.bar === 0)[i].r;
    app.settings.set('bars', [{ name: 'Main', items: ['undo', 'cut', 'copy'].map(act) }, { name: 'Bookmarks', items: [act('dual')] }]); app.test('bars', 'custom', true);
    const y = mid(at(0))[1], end = () => { snap('dock'); return app.test('where').width - 12; }, drag = (i, x) => app.test('mouse', ...mid(at(i)), x, y);
    drag(2, end()); ok('the last button docks to the right', ids() === 'undo,cut,gap,copy' && at(3)[2] > end() - 10, [ids(), at(3)]);
    drag(0, at(2)[2] - 20); ok('dropped on the right half it goes before that one', ids() === 'cut,gap,undo,copy', ids());
    drag(2, at(1)[0] + 20); ok('and on the left half back to the left', ids() === 'cut,undo,gap,copy', ids());
    drag(3, at(2)[0] + 20); ok('the space goes with the last one on the right', ids() === 'cut,undo,copy', ids());
    drag(0, at(2)[2] + 30); ok('the left side is the usual end', ids() === 'undo,copy,cut', ids());
    app.test('mouse', ...mid(where().buttons.filter(q => q.bar === 1)[0].r), end(), y); ok('from another toolbar too', ids() === 'undo,copy,cut,gap,dual', ids());
    app.test('bars', 'custom', false); app.settings.set('bars', was);
  });
  await step('Directory Opus', async () => {
    const icon = (r, n) => app.test('bars', 'icon', r, n), usual = JSON.stringify(app.settings.get('bars', null));
    app.button({ label: 'TestTool', run: () => {} }); app.test('command', 'Bring over Directory Opus\u2026'); await app.sleep(300); app.test('press', 0);
    for (let i = 0; i < 80 && app.settings.get('iconSet', '') !== 'opus'; i++) await app.sleep(50); await app.sleep(200);
    const b = items(0), f = items(1);
    ok('its toolbar comes over', b.map(x => x.type + ':' + (x.id || x.name || '')).join() === 'menu:view,act:dual,sep:,act:flat,folder:More things,search:,button:TestTool', b);
    ok('so does a menu with a program in it', b[4].items.length === 2 && b[4].items[0].id === 'undo' && /notepad\.exe" \{files\}$/i.test(b[4].items[1].command) && b[4].icon === 'set:opus.folder' && /explorer\.exe$/i.test(b[6].icon), b);
    ok('favorites come over with their names', f.length === 4 && f[0].name === 'A & B' && f[0].path === F + '\\A' && f[1].path === 'shell:RecycleBinFolder' && f[2].path === '' && f[3].items[0].path === F + '\\B', f);
    ok('what has no match is named', /Burn a disc/.test(JSON.stringify(state())), state().panel);
    ok('icons use the closest sheet as it is', String(icon('set:dual', 20)) === '22,22,FFC80000' && String(icon('set:dual', 30)) === '32,32,FFC80000' && String(icon('set:Sort by', 25)) === '25,25,FF0000C8', [icon('set:dual', 20), icon('set:dual', 30), icon('set:Sort by', 25)]);
    app.settings.set('theme', 'light'); ok('and change with the theme', String(icon('set:dual', 20)) === '22,22,FF640000', icon('set:dual', 20)); app.settings.set('theme', 'dark');
    ok('icons come from programs and pictures too', icon(app.env('WINDIR') + '\\explorer.exe', 20)[0] === 20 && String(icon(F + '\\Pics\\a.png', 20)) === '20,15,FF5C8CBE' && icon('set:nothing', 20) === null && icon(F + '\\none.png', 20) === null, [icon(app.env('WINDIR') + '\\explorer.exe', 20), icon(F + '\\Pics\\a.png', 20)]);
    snap('opus'); app.test('command', 'Bring over Directory Opus\u2026'); await app.sleep(200); app.test('press', 1); await app.sleep(200);
    ok('and everything can go back', JSON.stringify(app.settings.get('bars', null)) === usual && app.settings.get('iconSet', '') === '' && icon('set:dual', 20) === null, app.settings.get('bars', null));
  });
  lines.push(bad ? bad + ' FAILED' : 'All passed');
  app.writeText(OUT + '\\bars.txt', lines.join('\r\n'));
  app.test('quit');
})();
