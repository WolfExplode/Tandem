// Tests which program a bare name starts. run.ps1 puts Path\shims and Path\late on the PATH, in that order.
const D = app.env('TANDEM_FIXTURE') + '\\Path', OUT = app.env('TANDEM_OUT') + '\\path.txt', lines = []; let bad = 0;
const ok = (name, cond, extra) => { if (!cond) bad++; lines.push((cond ? 'ok    ' : 'FAIL  ') + name + (cond ? '' : '   got: ' + JSON.stringify(extra))); };
const started = async (name, cwd) => { try { await app.run([name, '100% sure'], { cwd: cwd || D }); } catch (e) { return String(e.message || e); } const r = app.test('console').runs; return r[r.length - 1].command.replace(D + '\\', ''); };
(async () => {
  try {
    app.mkdir([D, ...['shims', 'late', 'versions', 'versions\\1.0', 'versions\\2.0', 'versions\\2.0\\Scripts', 'project', 'project\\inside'].map(x => D + '\\' + x)]);
    const exe = app.env('SystemRoot') + '\\System32\\where.exe';
    await app.copyAs(['late\\zz-one.exe', 'late\\zz-two.exe', 'late\\zz-three.exe', 'versions\\1.0\\zz-one.exe', 'versions\\2.0\\zz-one.exe', 'versions\\2.0\\Scripts\\zz-two.exe'].map(x => [exe, D + '\\' + x]));
    for (const n of ['one', 'two']) app.writeText(D + '\\shims\\zz-' + n + '.bat', '@exit /b 0\r\n');
    app.writeText(D + '\\version', '1.0\r\n'); app.writeText(D + '\\project\\.python-version', '2.0\n');
    let c = await started('zz-one'); ok('the version pyenv is set to, though a later folder has the program', /^"?versions\\1\.0\\zz-one\.exe/.test(c), c); ok('any file name can be passed to it', /"100% sure"$/.test(c), c);
    c = await started('zz-one', D + '\\project\\inside'); ok('a project\'s own version comes first', /^"?versions\\2\.0\\zz-one\.exe/.test(c), c);
    c = await started('zz-two', D + '\\project'); ok('programs that came with packages', /^"?versions\\2\.0\\Scripts\\zz-two\.exe/.test(c), c);
    c = await started('zz-two'); ok('the batch file is used when that version lacks the program', /batch file/.test(c), c);
    c = await started('zz-three'); ok('programs further along the PATH are found', /^"?late\\zz-three\.exe/.test(c), c);
    c = await started('where.exe'); ok('and those of Windows', /System32\\where\.exe/i.test(c), c);
  } catch (e) { ok('path', false, String(e.stack || e)); }
  lines.push(bad ? bad + ' FAILED' : 'ALL PASSED'); app.writeText(OUT, lines.join('\n')); app.test('quit');
})();
