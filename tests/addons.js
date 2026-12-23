// Loads every addon, including the ones that are off by default, and draws the toolbar.
const OUT = app.env('TANDEM_OUT');
app.act('tree');
app.sleep(3000).then(() => { app.test('snap', OUT + '\\addons.png'); return app.sleep(1500); }).then(() => { app.test('snap', OUT + '\\addons.png'); app.writeText(OUT + '\\addons.txt', JSON.stringify(app.test('state', 99))); return app.sleep(4000); }).then(() => app.test('quit'));
