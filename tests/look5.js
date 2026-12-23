// Photographs the console with real programs in it. Run it through tests/hidden.py.
const R = app.env('TANDEM_FIXTURE'), OUT = app.env('TANDEM_OUT'), shot = n => app.test('grab', OUT + '\\' + n + '.png');
(async () => {
  app.pane.go(R + '\\A'); app.other.go(R + '\\A'); app.test('show', 1500, 900); await app.sleep(700); app.act('output'); await app.sleep(200); shot('console-empty');
  await app.run(['python', '-c', 'import sys;sys.exit("Something went wrong")'], { title: 'Broken' });
  await app.run(['python', '-c', 'for b in (40,41,42,43,44,45,46,47,100): print("".join("\\x1b[%d;%dm %3d "%(b,f,f) for f in list(range(30,38))+list(range(90,98)))+"\\x1b[0m")\nprint("\\x1b[1mbold\\x1b[0m \\x1b[4munder\\x1b[0m \\x1b[7mswapped\\x1b[0m \\x1b[38;2;255;120;0morange\\x1b[0m \\x1b[38;5;45m256\\x1b[0m caf\u00e9 \u5fc3\u97f3 \u2500\u2500\u2524 end")'], { title: 'Colors' }); await app.sleep(200); shot('console-colors');
  app.settings.set('theme', 'light'); await app.sleep(300); shot('console-light'); app.settings.set('theme', 'dark');
  const f = app.run(['python', '-c', 'import time\nprint("Encoding clip.mkv")\nfor i in range(0,60): print("\\rframe=%5d fps= 48 q=28.0 size= %6d KiB time=00:00:%02d.00"%(i*24,i*310,i),end="",flush=True); time.sleep(.05)'], { title: 'ffmpeg' });
  await app.sleep(1500); shot('console-running'); await f; app.test('console', 'all'); await app.sleep(100); shot('console-selected');
  app.test('quit');
})();
