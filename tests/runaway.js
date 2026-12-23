// An addon stuck in a loop must be stopped, and the app must keep working afterwards.
const OUT = app.env('TANDEM_OUT');
app.sleep(100).then(() => { while (true) {} });
app.sleep(200).then(() => { app.writeText(OUT + '\\runaway.txt', 'recovered: ' + app.test('state').toast); app.test('quit'); });
