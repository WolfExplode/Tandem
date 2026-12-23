// Opens PowerShell in the current folder.
app.command({ title: 'PowerShell here', group: 'Windows', key: 'Ctrl+Shift+P', run: () => app.run(['powershell', '-NoLogo'], { show: 'window', cwd: app.pane.path }) });
