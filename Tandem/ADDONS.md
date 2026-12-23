# Writing a Tandem addon

An addon is one `.js` file in the `addons` folder. Save it and Tandem reloads it straight away.
Turn addons on and off under **Tools > Addons**. Errors go to `data/addon-log.txt`.

Addons can do anything you can do on this PC: read, change and delete files, and start programs. Only add ones you trust.

```js
app.button({
  label: 'To MP3', icon: '\uE8D6',
  run: async () => {
    for (const f of app.pane.paths) await app.run(['ffmpeg', '-i', f, f + '.mp3'], { title: 'To MP3' });
  }
});
```

## Adding things

| Call | What you get |
|---|---|
| `app.button({label, icon, tip, run, ctrl})` | Toolbar button. `ctrl` runs on Ctrl+click. `icon` is an emoji or a Segoe MDL2 code |
| `app.command({title, key, group, run})` | Entry in the Tools menu, with a shortcut such as `'Ctrl+Shift+K'`. `group` puts it in a submenu |
| `app.menu({label, group, when(items), run(items)})` | Right-click entry |
| `app.panel({title, fields, buttons, change})` | A form along the bottom of the window (see below) |
| `app.mark(path, {color, icon})` | Colors a name or puts a mark beside it. `null` clears it. Set these again each time the addon loads |
| `app.column({title, width, align, value(item)})` | Column. Return text, a number, or `{text, sort}`; promises work too |
| `app.detail({label, value(item)})` | Line in the Details pane |
| `app.status(path => text)` | Text in the status bar |
| `app.search({hint, run(text)})` | The toolbar search box |
| `app.on('navigate' / 'select' / 'start' / 'moved', fn)` | Runs when that happens. `navigate` gets `(path, {from, active})`, `moved` gets `[[from, to], ...]` |

## Panels

```js
app.panel({
  title: 'Shout',
  fields: [
    { key: 'word', label: 'Word', value: 'hello', hint: 'shown when empty' },
    { key: 'loud', label: 'Louder', type: 'check' }
  ],
  change: (values, panel) => panel.preview(app.pane.selected.map(i => i.name + ' ' + values.word)),
  buttons: [{ label: 'Go', run: (values, panel) => panel.status(values.loud ? 'HELLO' : 'hello') }]
});
```

- Field `type`: `'text'` (the default), `'number'` (`null` when empty), `'check'`, `'choice'` (with `options`), `'folder'` or `'area'`
- `change` runs when the panel opens and shortly after each edit. Enter presses the first button and Esc closes the panel
- The panel has `.values`, `.set(key, value)`, `.preview(text or lines)`, `.status(text)` and `.close()`

`batch-rename.js` is a full example.

## The panes

`app.pane` is the active pane and `app.other` is the other one.

- `.path`, `.paths` (selected paths), `.selected`, `.items`
- `.go(path, {newTab: true})`, `.select(names)`, `.refresh()`, `.show(title, paths, groups)` (`groups` is optional: one heading per path)
- `.tabs`: read or replace the tabs. Each has `path`, `name`, `color`, `lock` and `current`
- `.filter = 'text'`
- `.view = 'details'`, `'thumbs'`, `'list'`, `'pictures'`, `'flat'`, `'flat-grouped'`, `'flat-files'`, `'flat-off'`, `'sort:-Size'`, `'group:Type'`, `'group:none'`, `'column:Length'`

An item has `name`, `path`, `ext`, `isDir`, `size` and `modified` (milliseconds).

## Running programs

`await app.run([program, ...args], options)` gives `{code, output, stopped}`. Each argument is quoted for you, so odd file names are safe.

- `show`: `'panel'` (live output with a Stop button, the default), `'hidden'`, `'window'` or `'detach'`
- `cwd`, `title`
- For very long selections pass `app.listFile(paths)`, a UTF-8 text file with one path per line

## Everything else

- Files: `readText`, `writeText`, `exists`, `list`, `rename`, `mkdir`, and `copy`, `move`, `trash` (these three return promises)
- More files: `copyAs(pairs)` and `moveAs(pairs)` take `[[from, to], ...]` with full paths. `renameAll(pairs)` returns `{done, problem}` and handles swapped names
- `find({dirs, names, skip, contains, kind, deep, hidden, minSize, maxSize, after, before})` returns a promise of items with `rel`, the path inside the folder
- `hash(path, 'sha256' or 'md5')`, `convertImage(from, to, {width, height, rotate, quality})`, `splitFile(path, size, folder)`, `joinFiles(parts, to)`: promises. `stop()` ends any that are running, and `find`
- `attributes(path, {readonly, hidden, system, archive, modified, created})`, `property(path, 'System.Title')` (a promise), `setProperty(path, name, value)`, `link(target, at, 'shortcut' / 'symbolic' / 'hard')`, `wallpaper(path)`
- Undo covers renames, copies, moves, deletes, links and new folders. For files made by `convertImage`, `splitFile`, `joinFiles` or a program, call `made('Convert 3 files', paths)`
- Asking: `ask(title, default)`, `confirm(text)`, `toast(text)`, `choose(['One', 'Two'])` (a menu; gives the position, or -1)
- Look: `settings.get(name, default)`, `settings.set(name, value)` for `theme`, `accent`, `checkboxes`, `gridLines` and `friendlyDates`
- `clipboard`, `env(name)`, `open(path, {args, verb, cwd})`, `log(...)`, `sleep(ms)`, `formatSize(n)`, `folderSize(path)`, `disk(path)`, `everything(query)`
- Remembering: `app.store.get(key, default)`, `app.store.set(key, value)`

Addons share one thread with the window. One that stays busy for 5 seconds is stopped, so use `app.run` for heavy work.
