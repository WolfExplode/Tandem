// Right-clicks every part of the window and checks what the menu offers. Run it through tests/hidden.py: one of the menus really opens.
const F = app.env('TANDEM_FIXTURE'), OUT = app.env('TANDEM_OUT'), lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const step = async (n, f) => { try { await f(); } catch (e) { ok(n, false, String(e.stack || e)); } };
const state = () => app.test('state', 99), snap = () => app.test('snap', OUT + '\\menus.png');
const settle = async () => { await app.sleep(60); for (let i = 0; i < 100 && state().loading; i++) await app.sleep(40); await app.sleep(60); snap(); };
const right = (where, want, ctrl) => app.test('right', where, want || '', !!ctrl), mid = (r) => [(r[0] + r[2]) / 2 | 0, (r[1] + r[3]) / 2 | 0];
const has = (name, menu, ...want) => ok(name, want.every(w => menu.some(m => m.startsWith(w))), menu);
const D = F + '\\Menus', BIN = 'shell:RecycleBinFolder';
(async () => {
  app.mkdir(D + '\\in\\deep'); ['a.txt', 'b.txt', 'c.txt'].forEach(n => app.writeText(D + '\\' + n, n));
  app.pane.tabs = [{ path: D }]; app.other.tabs = [{ path: F }]; await settle();
  await step('places', async () => {
    const bin = right(['place', BIN]); has('the Recycle Bin', bin, 'Open', 'Open in a new tab', 'Properties'); ok('it can be emptied', bin.some(m => /^\(?Empty the Recycle Bin/.test(m)), bin); ok('and has nothing for files', !bin.some(m => /Show in its folder|Copy the path/.test(m)), bin);
    has('This PC', right(['place', '']), 'Open', 'Drives', 'Map a network drive', 'Disk Management');
    has('a drive', right(['place', 'C:\\']), 'Folders inside', 'Clean up this drive', 'Properties');
    has('a folder', right(['place', D]), 'Open in the other pane', 'Paste into it', 'PowerShell here', 'Command Prompt here', 'Copy the path'); ok('no bookmarking from a menu', !right(['place', D]).some(m => /^\(?Bookmark/.test(m)));
    const file = right(['place', D + '\\a.txt']); has('a file', file, 'Open', 'Show in its folder', 'Copy the path'); ok('no folder entries on a file', !file.some(m => /tab|PowerShell/.test(m)), file);
    has('a program', right(['place', 'C:\\Windows\\notepad.exe']), 'Run as administrator');
    right(['place', D + '\\in'], 'Open in a new tab'); await settle(); ok('open in a new tab', app.pane.tabs.length === 2, app.pane.tabs); app.pane.tabs = [{ path: D }]; await settle();
    right(['place', D + '\\in'], 'Open in the other pane'); await settle(); ok('open in the other pane', app.other.path === D + '\\in', app.other.path);
  });
  await step('shells', async () => {
    const q = F + "\\it's 100% & \u2019odd"; app.mkdir(q); const said = (want) => { right(['place', q], want, true); return state().toast; };
    const p = said('PowerShell here'); ok('PowerShell as administrator', p === 'As administrator: powershell.exe -NoLogo -NoExit -Command "Set-Location -LiteralPath \'' + q.replace(/['\u2019]/g, '$&$&') + '\'"', p);
    const c = said('Command Prompt here'); ok('Command Prompt as administrator', c === 'As administrator: cmd.exe /k pushd "' + q + '"', c);
  });
  await step('hidden entries', async () => {
    const plain = () => right(['list', 500, 400]).map(m => m.replace(/&/g, '')), gone = ['properties', 'Open with Visual Studio', 'Scan with Microsoft Defender...'];
    app.pane.select([]); const all = plain(); ok('Windows adds entries', all.includes('Properties'), all);
    app.settings.set('hideEntries', gone); const less = plain(); ok('some can be left out', !less.some(m => /^(Properties|Open with Visual Studio|Scan with Microsoft Defender...)$/.test(m)) && less.length < all.length, less); ok('without two lines in a row', !less.some((m, i) => m === '-' && less[i + 1] === '-'), less); app.settings.set('hideEntries', []);
  });
  await step('inside a list', async () => {
    app.pane.tabs = [{ path: D }]; await settle(); const m = right(['inside', D], 'Open in a new tab'); await settle(); has('a folder in an open list', m, 'Open', 'Copy the path'); ok('opens from there', app.pane.tabs.length === 2 && app.pane.tabs[1].path === D + '\\in', app.pane.tabs); app.pane.tabs = [{ path: D }]; await settle();
  });
  await step('toolbar', async () => {
    const was = app.settings.get('bars'), items = [{ type: 'path', path: BIN }, { type: 'path', path: '' }, { type: 'path', path: D }, { type: 'act', id: 'bin' }, { type: 'act', id: 'undo' }, { type: 'run', name: 'Edit', command: 'notepad.exe {files}' }, { type: 'folder', name: 'Two', items: [{ type: 'path', path: D }, { type: 'path', path: F }] }, { type: 'act', id: 'newtab' }];
    app.settings.set('bars', [{ name: 'Mine', items }]); await settle();
    const at = (i) => mid(app.test('where').buttons.filter(b => b.item === i)[0].r), offers = (i, want) => right(at(i), want);
    const bin = offers(0); ok('the Recycle Bin on a toolbar can be emptied', bin.some(m => /^\(?Empty the Recycle Bin/.test(m)) && bin.some(m => m.startsWith('Remove from the toolbar')) && !bin.includes('Show in its folder'), bin);
    has('This PC on a toolbar', offers(1), 'Map a network drive', 'Rename the button'); has('a folder on a toolbar', offers(2), 'Paste into it', 'PowerShell here', 'Command Prompt here', 'Change where it goes');
    ok('removing comes last on every toolbar button', items.every((x, i) => offers(i).slice(-1)[0] === 'Remove from the toolbar'), items.map((x, i) => offers(i).slice(-1)[0]));
    ok('nor from a toolbar', !items.some((x, i) => offers(i).some(m => /^\(?Bookmark/.test(m))));
    [0, 1, 2, 3].forEach(i => ok('no ways to open it on toolbar button ' + i, !offers(i).some(m => /^(Open( in .*)?|Folders inside|Drives)$/.test(m)), offers(i)));
    ok('the Recycle Bin command too', offers(3).some(m => /Empty the Recycle Bin/.test(m))); has('undo', offers(4), 'Undo', 'Undo several'); has('a program button', offers(5), 'Run', 'Run as administrator', 'Show the program');
    offers(6, 'Open all its folders in tabs'); await settle(); ok('open a drop-down in tabs', app.pane.tabs.length === 3, app.pane.tabs); app.pane.tabs = [{ path: D }]; has('new tab', offers(7), 'New tab', 'Reopen closed tab');
    app.settings.set('bars', was || null); await settle();
  });
  await step('editing addons', async () => {
    const was = app.settings.get('bars'), py = D + '\\in\\deep\\my tool.py'; app.writeText(py, '#'); app.settings.set('editor', 'C:\\Ed\\notepad++.exe {file}');
    app.button({ label: 'Mine', source: py, run: () => {} }); app.command({ title: 'Breaks', run: async () => { throw new Error('(file-tools.js:16:1)'); } });
    app.settings.set('bars', [{ name: 'Mine', items: [{ type: 'command', id: 'Duplicate' }, { type: 'command', id: 'Folders only' }, { type: 'button', id: 'Mine' }, { type: 'run', name: 'Py', command: 'python "' + py + '" {files}' }] }]); await settle();
    const at = (i) => mid(app.test('where').buttons.filter(b => b.item === i)[0].r), said = (i, want) => { right(at(i), want); return state().toast; };
    const m = right(at(0)); ok('an addon button can be edited', m[0] === 'Run' && m[1] === 'Edit "file-tools"' && !m.some(x => /Reload addons|addons folder/.test(x)), m);
    const plain = said(0, 'Edit "file-tools"'); ok('a command with {file}', /^Editor: C:\\Ed\\notepad\+\+\.exe .*file-tools\.js"? ?$/.test(plain), plain);
    app.settings.set('editor', 'C:\\Ed\\notepad++.exe'); const n = said(0, 'Edit "file-tools"'); ok('at its line', /notepad\+\+\.exe -n16 .*file-tools\.js/.test(n), n);
    app.settings.set('editor', 'C:\\Ed\\Code.exe'); const c = said(0, 'Edit "file-tools"'); ok('at its line in VS Code', /Code\.exe -g .*file-tools\.js:16/.test(c), c);
    app.settings.set('editor', 'C:\\Ed\\vim.exe +{line} {file}'); const v = said(0, 'Edit "file-tools"'); ok('with {line}', /vim\.exe \+16 .*file-tools\.js/.test(v), v);
    const h = said(1, 'Edit "select-more"'); ok('at the call of a helper, not inside it', /vim\.exe \+12 .*select-more\.js/.test(h), h);
    [2, 3].forEach(i => { const s = said(i, 'Edit the script it runs'); ok('the script behind button ' + i, s.includes(py), s); });
    const list = right(['popup', 'tools'], 'Edit an addon > git'), g = state().toast; ok('any addon from the Tools menu', list.includes('Edit an addon > git') && /git\.js/.test(g), g);
    app.test('command', 'Breaks'); await app.sleep(50); snap(); has('an addon problem', right(['tip', 'Addon problem'], 'Edit the addon'), 'Edit the addon'); const e = state().toast; ok('opens where it failed', /vim\.exe \+16 .*file-tools\.js/.test(e), e);
    app.settings.set('editor', ''); app.settings.set('bars', was || null); await settle();
  });
  await step('the list', async () => {
    app.pane.select([]); const blank = right(['list', 500, 400]); has('a blank spot', blank, 'New folder', 'Paste', 'Sort by > ', 'Group by > ', 'Select all', 'PowerShell here', 'Command Prompt here');
    right(['list', 500, 400], 'Sort by > Descending'); await settle(); ok('sort from there', app.pane.items.filter(i => !i.isDir)[0].name === 'c.txt', app.pane.items.map(i => i.name)); right(['list', 500, 400], 'Sort by > Ascending'); await settle();
    const h = app.test('where').heads, x = (n) => h.filter(c => c[0] === n)[0][1] + 20; has('a column heading', right(['list', x('Size'), 8]), 'Sort by Size, ascending', 'Fit this column', 'Hide this column');
    right(['list', x('Size'), 8], 'Hide this column'); ok('hide a column', !state().shownCols.includes('Size'), state().shownCols); right(['list', x('Modified'), 8], 'Reset columns');
    app.pane.select(['in']); const y = [...Array(20)].map((_, i) => 50 + i * 10).filter(v => { right(['list', 60, v]); return app.pane.paths.join() === D + '\\in'; })[0]; has('a folder', right(['list', 60, y]), 'Rename', 'Archive > Compress to zip', 'Copy full path', 'Copy name'); ok('without what a click or Ctrl+K does', !right(['list', 60, y]).some(m => /^\(?(Bookmark|Open in (a new tab|the other pane)|Put on the shelf|Files > Move into)/.test(m)), right(['list', 60, y]));
  });
  await step('tabs, path and status', async () => {
    snap(); has('new tab button', right(['tip', 'New tab']), 'This PC in a new tab', 'New tab in > Downloads', 'New tab in > Recycle Bin', 'All tabs');
    has('path box', right(['tip', 'Click to type a path']), 'Type a path', 'Copy the path'); has('up', right(['tip', 'Up (']), 'Open in a new tab'); has('a folder in the path', right(['tip', 'Folders inside Menus']), 'Folders inside', 'Copy the path');
    const s = ['tip', 'Files: selected']; has('the counts', right(s), 'Select all', 'Select only the files', 'Invert selection', 'Copy this text'); right(s, 'Select only the files'); ok('select only the files', app.pane.paths.length === 3 && app.pane.paths.every(p => /txt$/.test(p)), app.pane.paths); right(s, 'Select nothing'); ok('select nothing', !app.pane.paths.length);
    const used = [...Array(101)].map((_, i) => right(['tip', i + '% full'])).filter(m => m.length)[0]; has('free space', used || [], 'Clean up this drive', 'Properties');
    app.toast('Hello'); snap(); has('a message', right(['tip', 'Hello'], 'Dismiss'), 'Copy this message'); snap(); ok('dismissed', !right(['tip', 'Hello']).length);
  });
  await step('details', async () => {
    if (!state().details) app.act('detail'); app.pane.go(F + '\\A'); await settle(); app.pane.select(['pic.png']); await app.sleep(700); snap();
    has('the name', right(['info', 'Click to rename']), 'Rename', 'Copy the name', 'Copy the path'); has('stars', right(['info', '3 stars']), '\u2605\u2605\u2605', 'No rating');
    app.act('detail');
  });
  await step('tree and panels', async () => {
    app.act('tree'); await app.sleep(100); has('the tree', right(['tree']), 'Hide the folder tree'); app.act('tree');
    app.test('command', 'Settings'); snap(); has('the bar of the bottom panel', right(['tip', 'Ctrl+J opens']), 'PowerShell', 'Command Prompt', 'Close all tools', 'Hide the bottom panel'); has('a tool', right(['tip', 'Settings']), 'Close', 'Move tab to > Left panel', 'Move tab to > Its own window');
    right(['tip', 'Ctrl+J opens'], 'Close all tools'); await app.sleep(50); snap(); const none = app.test('right', ['zones']).filter(t => t); ok('nothing is without a menu', !none.length, none);
  });
  await step('the bin page', async () => {
    app.pane.go(BIN); await settle(); const m = right(['list', 600, 500]); ok('blank spot in the bin', m.some(x => /Empty the Recycle Bin/.test(x)) && m.some(x => /Restore everything/.test(x)) && m.includes('Properties'), m);
    snap(); ok('its name in the path box', right(['tip', 'Click to type a path']).some(x => /Empty the Recycle Bin/.test(x)));
  });
  lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(OUT + '\\menus.txt', lines.join('\n')); app.test('quit');
})();
