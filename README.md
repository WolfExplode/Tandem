# Tandem

A small, script-friendly two-pane file explorer for Windows. The core browses files; other features are JavaScript addons.

- `Tandem/addons/`: the addons, including find, duplicates, synchronize, batch rename, picture conversion, archives and labels. Files named `my-*.js` are ignored by git. See [ADDONS.md](Tandem/ADDONS.md).
- `Tandem/data/`: your settings, created on first run.
- `src/`: the C++ source.
- `tests/`: `run.ps1` runs the tests hidden, on throwaway files.

Addons run on Chakra, the JavaScript engine built into Windows. Microsoft no longer adds features to it.

## Build

Needs Windows 10 or 11, Visual Studio 2022 with C++, and CMake.

```powershell
./build.ps1
```

This creates `Tandem/Tandem.exe`, a single file with nothing to install. The search box needs [Everything](https://www.voidtools.com/) running.
