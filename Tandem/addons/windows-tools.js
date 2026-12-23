// Shortcuts to parts of Windows, opened at the current folder where that makes sense.
const add = (title, run) => app.command({ title, group: 'Windows', run });
const here = () => app.pane.path || app.env('USERPROFILE');
add('Open in Explorer', () => { const s = app.pane.paths[0]; app.open('explorer.exe', { args: s ? '/select,"' + s + '"' : '"' + here() + '"' }); });
app.command({ title: 'PowerShell here', group: 'Windows', key: 'Ctrl+Shift+P', run: () => app.run(['powershell', '-NoLogo'], { show: 'window', cwd: app.pane.path }) });
add('Command Prompt here', () => app.run(['cmd', '/k'], { show: 'window', cwd: here() }));
add('PowerShell here as administrator', () => app.open('powershell.exe', { verb: 'runas', args: '-NoExit -NoLogo -Command "Set-Location -LiteralPath \'' + here().replace(/['\u2018-\u201b]/g, '$&$&') + '\'"' }));
add('Control Panel', () => app.open('control.exe'));
add('Windows settings', () => app.open('ms-settings:'));
add('Map network drive…', () => app.open('rundll32.exe', { args: 'shell32.dll,SHHelpShortcuts_RunDLL Connect' }));
add('Disconnect network drive…', () => app.open('rundll32.exe', { args: 'user.exe,WNetDisconnectDialog' }));
