// Drags the pane divider in a real, off-screen window and photographs it before anything else can repaint.
const R = app.env('TANDEM_FIXTURE'), OUT = app.env('TANDEM_OUT');
(async () => {
  app.pane.go(R + '\\Big'); app.other.go(R + '\\A'); app.test('show', 1500, 900); await app.sleep(1200);
  app.pane.view = 'thumbs'; await app.sleep(500);
  app.test('drag', -350, true); app.test('drag', 500, true); app.test('grab', OUT + '\\resize.png'); app.test('grab', OUT + '\\resize-dc.png', true);
  app.writeText(OUT + '\\resize.txt', 'done'); app.test('quit');
})();
