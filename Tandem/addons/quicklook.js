// Space previews the selected file in QuickLook (https://github.com/QL-Win/QuickLook), which has to be running.
// QuickLook only watches the keyboard in programs it knows, so Tandem tells it what to show.
let last = '', shown = false, used = false;  // shown is a guess: QuickLook doesn't say when its window is closed with the mouse
const tell = (what, path) => app.pipe('QuickLook.App.Pipe.{user}', 'QuickLook.App.PipeMessages.' + what + '|' + (path || '') + '|\n');
const close = () => { const was = shown; if (used) tell('Close'); shown = used = false; return was; };
const follow = () => {
  if (!used) return;
  const f = app.pane.focused, model = app.shared('model view');
  if (shown && f && model && model(f)) return close();
  if (f && f.path !== last && tell('Switch', f.path)) last = f.path;
};

app.command({ title: 'Quick Look', key: 'Space', group: 'Quick Look', run: (e) => {
  if (e && e.held) return;
  const f = app.pane.focused, path = f ? f.path : last;
  if (!path) return;
  if (!tell('Toggle', path)) return false;  // not running, so Space selects as usual
  shown = !(shown && path === last); used = true; last = path;
} });
app.command({ title: 'Close Quick Look', key: 'Esc', group: 'Quick Look', run: () => close() });
// The 3D view hands over what it can't show, and takes over what it can.
app.share('quick look', (path) => { const ok = tell('Toggle', path); if (ok) { shown = used = true; last = path; } return ok; });
app.on('select', follow);
app.on('active', follow);
app.on('open', () => { close(); });
