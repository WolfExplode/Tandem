# Tandem

A small, script-friendly two-pane file explorer for Windows. The core browses files; other features are JavaScript addons. Its details pane edits tags, ratings, covers and dates in place, for one file or many.

- **Tabs** in both panes, in named, colored groups that fold away, move together and can be kept on a toolbar. Shift+click selects a run of tabs and Ctrl+click adds one, then right-click to group, color, move or close the others.
- **Toolbars** you arrange yourself: drag folders, files and programs onto them, or right-click and choose Customize for every command, drop-down buttons, your own programs, names and icons. Coming from Directory Opus? Tools > Windows > Bring over Directory Opus copies its toolbar, favorites and icons.
- **History** of the folders you opened, by day and searchable (Ctrl+Shift+H).
- **Flat view** of everything inside a folder, filling in as it reads (Ctrl+B).
- **Console** along the bottom (Ctrl+`): scripts and command-line programs you start run in it, in tabs, instead of opening windows. You can type into them. Turn it off in Settings.
- **This PC** with each drive's kind, free space and file system, plus network places.

Ctrl+K finds any command, tab or folder by name.

- `Tandem/addons/`: the addons, including find (by rules, also inside PDF and Office files), duplicates, synchronize, batch rename, picture conversion, archives and labels. Files named `my-*.js` are ignored by git. See [ADDONS.md](Tandem/ADDONS.md).
- `Tandem/data/`: your settings, created on first run.
- `src/`: the C++ source.
- `tests/`: `run.ps1` runs the tests hidden, on throwaway files.

Addons run on Chakra, the JavaScript engine built into Windows. Microsoft no longer adds features to it.

## Build

Needs Windows 10 or 11, Visual Studio 2022 with C++, and CMake.

```powershell
./build.ps1
```

If Tandem is running, an Update button appears on its toolbar a few seconds after a build. It starts the new version with the same tabs.

This creates `Tandem/Tandem.exe`, a single file with nothing to install. The search box needs [Everything](https://www.voidtools.com/) running. In big folders it also gives sizes and speeds up Find files; without it, the disk is read instead. Folders you exclude in Everything's options may be left out of both.
