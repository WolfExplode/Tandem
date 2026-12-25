# Writing a Tandem addon

An addon is one `.js` file in the `addons` folder. Save it and Tandem reloads it straight away.
To change one, right-click its button and choose **Edit**: your editor opens it at the line that makes the button. **Tools > Edit an addon** lists them all, and Ctrl+Enter in Ctrl+K edits the addon behind a command. Clicking an "Addon problem" message opens the line that failed.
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
| `app.button({label, icon, tip, run, ctrl, source})` | Toolbar button. `ctrl` runs on Ctrl+click. `icon` is an emoji or a Segoe MDL2 code. `source` is the path of a script the button runs, such as a `.py`, and adds "Edit the script it runs" to its menu |
| `app.command({title, key, group, run, source})` | Entry in the Tools menu, with a shortcut such as `'Ctrl+Shift+K'`. `group` puts it in a submenu. `run` gets `{held}`, true while the key repeats. If it returns `false`, the key does what it usually does. `source` works as for a button |
| `app.menu({label, group, when(items), run(items)})` | Right-click entry. `label` can be a function of the items that gives the text, or `''` to leave the entry out |
| `app.panel({title, fields, buttons, change})` | A form in a tab, in any of the docks (see below) |
| `app.mark(path, {color, icon})` | Colors a name or puts a mark beside it. `null` clears it. Set these again each time the addon loads |
| `app.column({title, width, align, value(item)})` | Column. Return text, a number, or `{text, sort}`; promises work too |
| `app.detail({label, value(item)})` | Line in the Details pane, and in the box shown when the mouse rests on a file |
| `app.section({title, rows(items), when(items), search})` | A section of the Details pane that starts closed (see below) |
| `app.status(path => text, {click(path)})` | Text in the status bar, or `{text, tip}`. With `click` it can be pressed. It is asked for again every few seconds, or at once after `app.refreshStatus()` |
| `app.search({hint, run(text), menu(text, live)})` | The toolbar search box. `{folder}` in `hint` becomes the folder name. `menu` runs when its arrow is clicked; `live` is true while typing or showing results. Returns an object whose `hint` you can set |
| `app.quick({key, title, run(text)})` | A symbol such as `'>'` that starts a line in the palette (Ctrl+K). Commands and tabs are listed there by themselves |
| `app.marks({path: {color, icon}, ...})` | All of this addon's marks at once, replacing the ones it set this way before. Other addons' marks and rules win |
| `app.markRule('*.psd', {color, icon})` | The same for every name that fits a pattern. A mark on the file itself wins |
| `app.on('open', (item, {ctrl, tab}) => ...)` | Runs before something is opened. Return `true` to take over |
| `app.on('navigate' / 'select' / 'start' / 'moved' / 'active' / 'focus', fn)` | Runs when that happens. `active` is another pane or folder tab being picked, `focus` is Tandem coming to the front. `navigate` gets `(path, {from, active})`, `moved` gets `[[from, to], ...]` |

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

- Field `type`: `'text'` (the default), `'number'` (`null` when empty), `'check'`, `'choice'` (with `options`), `'folder'`, `'area'` or `'button'` (a quiet one that calls `cell` with its `key`; `set` gives it its text)
- Each panel is a tab, and several can be open at once. `dock` says where it would like to open: `'left'`, `'middle'`, `'middle2'`, `'right'` or `'bottom'` (the default). Once the user has moved it, it opens where they put it. `icon` is what its tab shows, as for a button; without one it is that of the button with the same label. Opening one with the same title again starts it afresh in the same tab. A panel out of view keeps working: its methods still apply. The user can move a panel to another dock, among the folders or to a window of its own; nothing changes for the addon, but it can become narrow or tall
- A panel still open when Tandem closes is opened again at the next start, by running the addon's command with the same title as the panel. What was typed in it isn't kept. Give the two different titles if the panel shouldn't come back
- `height` asks for more room than usual, in pixels. The user can drag it smaller
- Closing a panel stops the searches, conversions and other long tasks its addon started, as `app.stop()` does. `close: () => …` runs when it is closed
- `change` runs when the panel opens and shortly after each edit. Enter presses the first button and Esc closes the panel
- The panel has `.values`, `.set(key, value)`, `.preview(text or lines)`, `.status(text)`, `.button(position, {label, hidden})`, `.show(keys, on)` (fields start out of sight with `hidden: true`) and `.close()`
- `.folder` is the folder the panel is about. That is the active one, unless its tab is in a group with folders: then it is the one used last in that group, and `active` runs when it may have changed. `git.js` goes by it, so that one tab group can hold a project

`rename.js` is a full example.

### Rows

For lists that grow and shrink, such as the rules in `find-files.js`. They take the space beside the fields.

```js
let names = ['one'];
const rows = () => names.map((value, i) => ({ indent: 0, cells: [{ key: 'n' + i, value }, { key: 'x' + i, type: 'button', value: 'Remove', w: 80 }] }));
app.panel({ title: 'Names', rows: rows(), cell: (key, value, panel) => {
  const i = +key.slice(1);
  if (key[0] === 'n') names[i] = value; else { names.splice(i, 1); panel.rows(rows()); }
} });
```

- Cell `type`: `'text'` (the default), `'check'`, `'choice'` (with `options`), `'button'`, `'label'` or `'area'`. A single `'area'` fills all the space
- `w` is the width. Cells without it share what is left. `tip`, `hint` and `focus: true` are optional. `quiet: true` drops the box around a button, and a Segoe MDL2 character as its `value` makes it an icon. `hover: true` shows a cell only while its row is in use. `faint: true` on a row grays its text
- `cell` runs when something is typed, picked or pressed. `panel.rows(list)` replaces the rows and keeps the cursor where it was

### Lists and code

For long lists and diffs, as in `git.js`. A panel with `views` lays them out in columns the user can resize.

```js
app.panel({
  title: 'Colors', height: 300,
  views: [{ key: 'names', share: 1 }, { key: 'text', share: 2, code: true }],
  fields: [{ key: 'find', at: 'over:names', hint: 'Find' }, { key: 'go', type: 'button', at: 'right', value: 'Go', main: true }],
  change: (v, p) => p.view('names', { rows: ['red', 'green'].filter(n => n.includes(v.find)).map(n => ({ id: n, text: n, tick: 1 })) }),
  cell: (key, value, p) => p.status(p.picked('names').join()),
  view: (what, key, ids, more, p) => { if (what === 'pick') p.view('text', { rows: [{ id: '1', kind: 'add', b: 1, text: ids.join() }] }); }
});
```

- A view has `key`, `share` (of the width), `code` (fixed-width letters and line numbers), `many: false` (one row at a time), `paths` (the folder part is gray), `empty` (what it says without rows) and `hidden`
- `panel.view(key, {rows, pick, top, empty, more, pictures})` fills it. Rows with the same `id` as before stay picked. `pick` lists the ids to pick, `top` scrolls up, `more: true` asks for more rows near the end, and `pictures` shows `[[label, path], ...]` instead of rows
- A row has `id`, `text`, `side` (at the right), `cells` (a list of columns at the right, in line with those of the other rows; each is text or `[text, color]`), `color`, `sideColor`, `icon`, `tags`, `bold`, `faint`, `indent` and `fold` for a tree (`true` is open, `false` closed, and `'none'` leaves room for the arrow), `head: true` for a heading, and `tick`: 0, 1 or 2 for partly. In code it has `kind` (`add`, `del`, `hunk`, `note` or `title`), the line numbers `a` and `b`, and `mark: [from, to]` for the part that changed
- `view` hears `'pick'`, `'tick'` (`more` is on or off), `'open'` (double-click or Enter), `'menu'` (right-click), `'delete'`, `'more'`, `'size'` and `'fold'` (`more` is on when the row should open; send the rows again)
- Fields go where `at` says: `'left'` or `'right'` for buttons in the top line, `'over:key'` or `'under:key'` for the column of a view. `main` fills a button with color and `plain` makes it gray
- The panel also has `.picked(key)`, `.look(key, {label, main, on, off})` for buttons, `.focus(key)`, `.front()` and `.seen`. `.show` works on views too, so give views and fields different keys. Ctrl+Enter in a box calls `cell` with `'enter'`. Enter in a box of one line with `enter: true` calls it with the key of the box and `'enter'`

### What another program draws

A view with `live: true` shows the pictures of a program, such as `view3d.exe` in `models.js`. The program has no window and ends with the panel.

- `panel.live(key, ['program.exe', ...], env)` starts it. The last argument it gets is the name of a shared memory of 3840 × 2160 × 4 bytes
- It writes a picture there, a row after another, as 0xAARRGGBB, and then the line `frame W H` to its output. It waits for the line `next` before it writes another. The parts of a line have tabs between them
- It hears `size W H`, `background R G B`, `drag BUTTON DX DY` (0 to turn, 1 to move, 2 with Shift for the light), `wheel N`, `reset` for a double-click and `reset light` for one with Shift
- `panel.say(key, 'word', ...)` sends it a line of your own. Its other lines come to `view` as `'heard'`, with the line in `more`. `'ended'` tells that it stopped, and `'key'` that a letter or digit was pressed, as `W` or `Ctrl+W`
- A panel with `peek: true` opens in a window over Tandem and leaves the keyboard in the list. Space and Esc close it, and the arrows move in the list. Once the user puts it in a dock it opens there. `.peeking` tells which

## Lists in a tab of their own

A tab that belongs to the addon and holds one list, such as the assets of `assets.js`. Everything in it works as in a folder: selecting, dragging, sorting, thumbnails, the details.

```js
const list = app.listTab({ key: 'big', title: 'Big files', icon: '\uE8B7', empty: 'Nothing big here', fill: async () => list.fill(await app.find({ dirs: app.dataFolder, minSize: 1e6 })) });
app.command({ title: 'Big files', run: () => list.open() });
```

- `fill` runs when the tab needs its items: when it opens, also after a restart, and with `true` when the user refreshes it. `list.fill(items, groups, {keep})` takes the same as `pane.show`; `keep` keeps the selection and the scrolling. It works while the tab is out of view
- `list.sift({text, kinds, under})` shows only what has every word, is of one of the `kinds` and is below a folder, without sending the items again. It returns how many are left
- The list also has `.open()` (`.open(false)` leaves it in the background), `.close()`, `.isOpen`, `.seen`, `.active`, `.items`, `.selected`, `.tiles` and `.id`, which `app.pane.list` is while the tab is the active one. Folders the user opens from it go in a tab beside it
- An app of several tabs stays tidy when one of them is its home. In `assets.js` that is the panel: the command opens both, the panel's `close` closes the list, and picking something in the panel brings the list back if it was closed

## Sections in the Details pane

For details that are slow to read. `rows` runs only while the section is open, once the selection settles.

```js
app.section({
  title: 'Checksums',
  when: (items) => items.length === 1 && !items[0].isDir,
  rows: async ([file]) => ['Of the contents', ['MD5', await app.hash(file.path, 'md5')], ['SHA-256', await app.hash(file.path)]]
});
```

- `rows` gets the selected items and returns, or promises, a list of `[label, value]` or `{label, value}`. A plain string is a heading
- `when` hides the section when it returns false. It runs on every selection, so keep it quick. Leave it out to always show the section
- `search: true` adds a box that filters the rows
- An answer that arrives after the selection has changed is dropped. If `rows` fails, the section shows the error's message
- Tandem remembers which sections are open

## The panes

`app.pane` is the active pane and `app.other` is the other one.

- `.path`, `.paths` (selected paths), `.selected`, `.items`, `.focused` (the selected item the keyboard is on, or `null`)
- `.go(path, {newTab: true})`, `.select(names)`, `.refresh()`, `.show(title, paths, groups)` (`groups` is optional: one heading per path)
- `.show` also takes tiles that stand for several files, as in `assets.js`: `{label, files: [path, ...], note, kind, picture}`. `note` is the line under the name, `kind` is what the Type column says and `picture` is the file to show. Copying, dragging, tagging, renaming and deleting such a tile does so for all of its files. Give files as `app.find` returned them and the disk isn't asked again. With `{keep: true}` as the fourth argument a new list replaces the one with the same title, and the selection and scrolling stay
- `.selected` and `.paths` hold every file of the selected tiles. `.tiles` holds the tiles themselves, with their `label`, `note` and `files`. `.title` is the title of the list on show, or `''` for a folder
- `.tabs`: read or replace the tabs. Each has `path`, `name`, `color`, `lock`, `current` and, for a tab in a group, `group` with its `name`, `color` and `shut`
- `.filter = 'text'`
- `.shown` is false for the other pane while only one is on screen. It keeps its folder and selection, so check this before using them
- `.view = 'details'`, `'thumbs'`, `'list'`, `'pictures'`, `'flat'`, `'flat-grouped'`, `'flat-files'`, `'flat-off'`, `'sort:-Size'`, `'group:Type'`, `'group:none'`, `'column:Length'`

An item has `name`, `path`, `ext`, `isDir`, `size` and `modified` (milliseconds).

## Running programs

`await app.run([program, ...args], options)` gives `{code, output, stopped}`. Each argument is quoted for you, so odd file names are safe.

- `show` says where it runs:
  - `'console'` (the default): in the console, a real terminal. The program can use colors and ask questions, and is stopped when Tandem closes. `output` is the text as shown there
  - `'app'`: for a program with a window of its own. What it prints appears in the console, which opens at the first line. It can't be typed into, and it carries on when Tandem closes
  - `'hidden'`: only you see it. `output` is exact, so use this when you read it
  - `'window'`: a separate console window. `'detach'`: on its own, unseen
- `cwd`, `title`
- `heard(text)` gets the output as it comes, with its color codes, until it returns `true`
- Programs in the console find `TANDEM_CONSOLE=1` in their environment. `pythonw`, `pyw` and `javaw` are run as `python`, `py` and `java`, so that they can be heard
- What a program starts shares its console too, unless it asks Windows for a new window (`start` in a batch file does) or keeps the output to itself
- For very long selections pass `app.listFile(paths)`, a UTF-8 text file with one path per line. Tandem deletes it after a day

For a tool that deserves a window of its own, see [apps/README.md](apps/README.md).

### Unseen, with exact output

`await app.exec([program, ...args], {cwd, env, input, bytes, saveTo})` gives `{code, output, error, cut}`. It never appears in the console, and many can run at once.

- `input` is typed into the program. `env` adds to its environment
- `bytes: true` gives and takes one character per byte, for text that may not be UTF-8
- `saveTo` writes the output to a file instead. `cut` is true if there was more than 24 MB
- Batch files don't work here

## Everything else

- Files: `readText`, `writeText`, `exists`, `list`, `rename`, `mkdir` (one path or a list), and `copy`, `move`, `trash` (these three return promises)
- More files: `copyAs(pairs)` and `moveAs(pairs)` take `[[from, to], ...]` with full paths. `renameAll(pairs)` returns `{done, problem}` and handles swapped names
- `pictures({types: ['.abc'], make: async (path, to) => …})` makes thumbnails for files that Windows has none of. Write a PNG to `to`, or an empty file if it can't be done. They are kept, and asked for again when the file changes. `models.js` is an example
- `share('name', f)` offers a function to other addons, and `shared('name')` gives it, or nothing if no addon has it. Look it up when you need it, as addons load in the order of their names
- `pickFolder(from)` asks the user for a folder, and gives its path or `''`
- `find({dirs, names, skip, contains, kind, deep, hidden, minSize, maxSize, after, before, tags, stars, limit})` returns a promise of items with `rel`, the path inside the folder. It stops at 100,000 unless `limit` says otherwise. For more, give it rules (see below)
- `hash(path, 'sha256' or 'md5')`, `convertImage(from, to, {width, height, rotate, quality})`, `splitFile(path, size, folder)`, `joinFiles(parts, to)`: promises. `stop()` ends any that this addon is running, and `find`
- `await meta(path)` gives a file's details: `title`, `artist`, `album`, `year`, `comment`, `tags` (a list), `rating` (0 to 5), `cover` (true or false) and more, with `editable` listing what can be changed. `await setMeta([{path, title, tags, rating, cover}], 'Undo label')` changes them in one step that can be undone, and gives a list of problems. `cover` takes a picture file, and `''` clears a field
- `attributes(path, {readonly, hidden, system, archive, modified, created})`, `property(path, 'System.Title')` (a promise), `setProperty(path, name, value)`, `link(target, at, 'shortcut' / 'symbolic' / 'hard')`, `wallpaper(path)`
- Undo covers renames, copies, moves, deletes, links and new folders. For files made by `convertImage`, `splitFile`, `joinFiles` or a program, call `made('Convert 3 files', paths)`
- Asking: `ask(title, default)`, `confirm(text)`, `toast(text)`, `choose(['One', 'Two'])` (a menu; gives the position, or -1). An entry can be `{label, on, dot, off}` for a tick, a dot or grayed out, `''` is a line, and `{at: 'search'}` as the second argument opens it under the search box
- Look: `settings.get(name, default)`, `settings.set(name, value)` for `theme`, `accent`, `checkboxes`, `gridLines`, `friendlyDates`, `hoverInfo`, `autoThumbs`, `editsChangeDate`, `blankUp`, `console` (double-clicked and toolbar programs run in the console), `shell` (the first shell in the menus, `'powershell.exe -NoLogo'`), `hideEntries` (entries of Windows and other programs to leave out of the right-click menu, by name: `['Open with Visual Studio']`), `editor` (what Edit opens: a program, or a command such as `'vim.exe +{line} {file}'`; empty finds one), `history`, `closeToTray`, `lockBars`, `typing` (`'filter'` or `'find'`), `aliases` (short folder names) and `bars` (see below)
- `startup()` and `admin()` tell whether Tandem starts with Windows and runs as administrator. `startup(true)` and `admin(true)` change it and return how it is now. Turning administrator on makes Windows ask, then restarts Tandem. `opensFolders()` works the same way, for whether Tandem opens the folders of other programs
- `watch(folders, fn)` calls `fn(folder)` soon after something changes anywhere inside them. Each call replaces the list; `[]` stops it. `showing` is false while Tandem is in the tray or minimized
- `act(name)` runs one of Tandem's own commands, such as `act('dual')`. Their names are in `src/acts.h`
- `pipe(name, text)` sends text to a program listening on a named pipe, and returns false if none is. `{user}` in the name becomes your Windows user ID (SID)
- `clipboard`, `env(name)`, `open(path, {args, verb, cwd})` (a folder opens in a new tab), `log(...)`, `sleep(ms)`, `formatSize(n)`, `folderSize(path)`, `disk(path)`, `everything(query, {max, matchCase, wholeWords, matchPath, matchAccents})`
- Remembering: `app.store.get(key, default)`, `app.store.set(key, value)`

## Search rules

```js
await app.find({ dirs: 'D:\\Papers', where: { match: 'all', rules: [
  { what: 'contents', value: 'state of the art' },
  { what: 'size', max: 10 * 1048576 },
  { match: 'any', rules: [{ what: 'ext', is: 'equals', value: 'pdf' }, { what: 'System.Author', value: 'Smith' }] }
] } });
```

- Groups: `match` is `'all'`, `'any'` or `'none'`. With `inside: true` it finds folders that directly hold such an item
- Text: `what` is `name`, `stem`, `ext`, `path`, `folder`, `contents`, `type`, `target` or `label`. `is` is `'contains'` (the default), `'equals'`, `'starts'`, `'ends'`, `'like'` (wildcards), `'regex'`, `'any'` or `'all'` (words) or `'empty'`. Add `matchCase`, `wholeWords` or `matchAccents`
- Numbers: `min` and `max` for `size`, `folderSize`, `items`, `pathLength`, `modified`, `created`, `opened` (milliseconds) or `timeOfDay` (minutes)
- `what` can also be a Windows property such as `'System.Title'`, or a list of them. With `min` or `max` it is compared as a number; add `date: true` for dates
- `{what: 'is', value}` is `file`, `folder`, `link`, `readonly`, `hidden`, `system`, `archive`, `compressed`, `encrypted`, `offline`, `pinned` or `notIndexed`
- `not: true` turns a rule around. A file that can't be tested, such as one that can't be read, passes neither way
- Contents covers text files up to 64 MB, Word, Excel and PowerPoint files, PDFs, and other documents that Windows has a reader for. Scanned pages have no text to find
- Beside `where`: `from` (a list of paths to look at instead of whole folders), `partial: true` (keep what was found when stopped) and `progress({looked, found, unread})`. `unread` counts the files and folders that couldn't be read

`skip` takes names, wildcards and paths. `node_modules\*` keeps the folder and leaves out what is in it.

## The toolbars

`settings.get('bars')` is a list of toolbars, or `undefined` while they are the usual ones. Setting it changes them at once, and setting it to `null` puts the usual ones back.

```js
app.settings.set('bars', [{ name: 'Mine', big: true, items: [
  { type: 'menu', id: 'view' },                                     // view, tools, more, help, places
  { type: 'act', id: 'dual', show: 'icon' },                        // show: both, icon or text
  { type: 'path', path: '%USERPROFILE%\\Downloads', name: 'New' },  // a folder, file or program
  { type: 'folder', name: 'Work', items: [] },                      // a drop-down button
  { type: 'run', name: 'Edit', command: 'notepad.exe {files}' },    // also {file} {folder} {other}
  { type: 'command', id: 'Settings' },                              // an addon command, by title
  { type: 'button', id: 'My button' },                              // an addon button, by label
  { type: 'sep' }, { type: 'gap' }, { type: 'search' }, { type: 'addons' }
] }]);
```

A button can also have `color` and `icon`: an emoji, a Segoe MDL2 character, or the path of a picture, icon or program (`tool.exe,2` takes its third icon). A toolbar with `off: true` is hidden. Buttons made with `app.button` appear where `addons` is, unless they have a place of their own.

`app.usualToolbars` is the starting set, and `app.buttons` lists the labels of all addon buttons.

### Icon sets

`settings.set('iconSet', 'mine')` gives the commands and menus the icons in `Tandem/data/icons/mine` (a full path works too), and `''` goes back to Tandem's own. The folder holds the pictures and an `icons.json`:

```json
{
  "sheets": [{ "file": "small.png", "size": 22 }, { "file": "large.png", "size": 32 }],
  "icons": { "dual": [1, 4], "Sort by": [2, 4], "trash": "bin.png" },
  "dark": { "dual": [1, 1] }
}
```

`[column, row]` counts from 1 and is the same on every sheet. `dark` replaces icons in the dark themes. Names are the commands and menus in `src/acts.h`, or the text of a menu entry. Anything left out keeps its usual icon, and a button can use any of them with `icon: 'set:dual'`.

Addons share one thread with the window. One that stays busy for 5 seconds is stopped, so use `app.run` for heavy work.
