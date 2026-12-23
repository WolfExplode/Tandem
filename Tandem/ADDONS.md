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
| `app.command({title, key, run})` | Entry in the Tools menu, with a shortcut such as `'Ctrl+Shift+K'` |
| `app.menu({label, when(items), run(items)})` | Right-click entry |
| `app.column({title, width, align, value(item)})` | Column. Return text, a number, or `{text, sort}`; promises work too |
| `app.detail({label, value(item)})` | Line in the Details pane |
| `app.status(path => text)` | Text in the status bar |
| `app.search({hint, run(text)})` | The toolbar search box |
| `app.on('navigate' / 'select' / 'start', fn)` | Runs when that happens |

## The panes

`app.pane` is the active pane and `app.other` is the other one.

- `.path`, `.paths` (selected paths), `.selected`, `.items`
- `.go(path, {newTab: true})`, `.select(names)`, `.refresh()`, `.show(title, paths)`
- `.filter = 'text'`
- `.view = 'details'`, `'thumbs'`, `'flat'`, `'flat-grouped'`, `'flat-files'`, `'flat-off'`, `'sort:-Size'`, `'group:Type'`, `'group:none'`, `'column:Length'`

An item has `name`, `path`, `ext`, `isDir`, `size` and `modified` (milliseconds).

## Running programs

`await app.run([program, ...args], options)` gives `{code, output, stopped}`. Each argument is quoted for you, so odd file names are safe.

- `show`: `'panel'` (live output with a Stop button, the default), `'hidden'`, `'window'` or `'detach'`
- `cwd`, `title`
- For very long selections pass `app.listFile(paths)`, a UTF-8 text file with one path per line

## Everything else

- Files: `readText`, `writeText`, `exists`, `list`, `rename`, `mkdir`, and `copy`, `move`, `trash` (these three return promises)
- Asking: `ask(title, default)`, `confirm(text)`, `toast(text)`
- `clipboard`, `env(name)`, `open(path)`, `log(...)`, `sleep(ms)`, `formatSize(n)`, `folderSize(path)`, `disk(path)`, `everything(query)`
- Remembering: `app.store.get(key, default)`, `app.store.set(key, value)`

Addons share one thread with the window. One that stays busy for 5 seconds is stopped, so use `app.run` for heavy work.
