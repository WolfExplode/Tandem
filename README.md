# Tandem

A small, script-friendly two-pane file explorer for Windows. The core browses files; other features are JavaScript addons. Its details pane edits tags, ratings, covers and dates in place, for one file or many.

- **Tabs** in named, colored groups that fold away and move together. Shift+click selects a run of tabs and Ctrl+click adds one, then right-click to group, color, move or close the others. Drag folders between the tabs or beside them to open them in new ones.
- **Toolbars** you arrange yourself: drag folders, files and programs onto them, or right-click and choose Customize for every command, drop-down buttons, your own programs, names and icons.
- **History** of the folders you opened, by day and searchable (Ctrl+Shift+H).
- **Recycle Bin** as a page in a pane: see where each file was, and restore it.
- **Flat view** of everything inside a folder, filling in as it reads (Ctrl+B).
- **Docks:** two in the middle, and a left, right and bottom one that collapse. Each has a row of tabs, and any tab can go in any of them: folders, the details, the folder tree, the console, and tools such as Git and Find files. Drag a tab to another dock or to an edge of the window, or right-click it and choose Move to. Each opens where you last put it. Drag a dock's edge to resize it, or all the way to collapse it to its tabs. Ctrl+J hides the bottom one.
- **Projects as tab groups:** put Git in a group with the folders of a project, and it follows the last one you used there.
- **Windows of their own:** drag a tool, a program or the details out of Tandem, and drop the window on a dock to put it back.
- **Console** (Ctrl+`): scripts and command-line programs you start run in it instead of opening windows. You can type into them. Turn it off in Settings.
- **Git** (Ctrl+Shift+G): changed files get a colored name, and the status bar shows the branch. The tab has commits (whole files or single lines), branches, stashes, conflicts, history you can rearrange, and GitHub pull requests. In a folder that holds repositories, at any depth, it lists them all with their branch, changes and commits to push or pull. Double-click one to work on it there, or fetch and pull them together. It uses the [git](https://git-scm.com/) you have, and [gh](https://cli.github.com/) for the GitHub parts. Turn it off under Tools > Addons.
- **Quick Look** with Space, if [QuickLook](https://github.com/QL-Win/QuickLook) is running. The preview follows the selection; Space or Esc closes it. Ctrl+Space selects without previewing.
- **3D view** with Space on a model, or on a material in the Library, if [F3D](https://f3d.app) is installed. Drag to turn, right-drag to move, the wheel to come closer, Ctrl+W to see the wireframe, double-click to start over. Light comes from an HDRI: hold Shift and drag to turn it around the model, as in Substance Painter, and double-click with Shift to turn it back. It starts with a studio; Light lists the HDRIs of your Library, and Backdrop shows the one in use behind the model. Space on an HDRI shows it with a mirror and a matte ball. All are brought to about the same brightness. For FBX and OBJ it finds the color, normal, roughness, metalness and other maps by itself, also when the model has lost track of them. Materials show on a ball or tiled. The view follows the selection, and other files go on to QuickLook. It opens in a window over Tandem; put it in a dock and it stays there.
- **Library** (Ctrl+Shift+E): the 3D assets of all the folders you add to it, in one place, with one tile per material, model, HDRI, project or picture. The Library panel has the search, the kinds and the folders with their counts; what you pick there shows in the Assets tab, which works like any folder. They open and close together. Search by name, size (`brick 4k`), file type or folder. It opens at once from what it remembers, and follows changes on the disk. Right-click a folder anywhere to add it, and one in the panel to leave it out or remove it. The gear opens its settings: the folders and what is left out of each, folder names to leave out everywhere, and the kinds to show. Your files stay where they are. Texture maps are grouped by their names, with their sizes and preview, and a tile drags, copies, tags, renames and deletes all of its files. Right-click to correct a group. To see just one folder this way, right-click it and choose Asset > Show as assets.
- **Find look-alikes:** right-click an asset in the Library, or any picture in a folder, to see the assets that look most like it, best first. The kinds, folders and search narrow them down, and the line at the top of the panel takes you back. Or describe what you want in the Library's search box, such as *old wooden planks*, and press Enter. It runs on your PC, on the graphics card if there is one. The first time it looks at every picture; after that only at new ones. It needs [a few files](#find-look-alikes).
- **Find a picture by any part of it:** press Ctrl+Shift+F and cut something out of the screen, such as a paused video. Or right-click a picture and choose Find this on my computer, or use Find the copied picture under Tools > Find after Win+Shift+S. You get the pictures that contain it, also at another size, and those that look similar. Cut out a face and it looks for that person instead. Pick the folders or drives under Tools > Find > Picture search settings, where you can also erase everything it knows, faces included. It all stays on your PC, and needs [a few files](#find-look-alikes).
- **Thumbnails** from Windows and the programs that add their own, such as Icaros. In the Library, a material without a picture of its own is drawn on a ball from its maps, and textures that don't repeat stay flat. Models that Windows has no thumbnail for, such as very large ones, are drawn by [F3D](https://f3d.app) if you have it. Text files, scripts and code show their first lines.
- **Details under the mouse:** rest it on any file or folder to see its type, size and date, and what its kind has: length, bit rate and sample rate, dimensions, artist, pages, version, lines of text, what a folder contains. Turn it off in Settings.
- **This PC** with each drive's kind, free space and file system, plus network places.
- **Right-click anything:** drives, This PC, the Recycle Bin, folders in the path or tree, toolbar buttons, tabs, column headings, the status bar, dividers, stars and tags each have a menu of their own. In the lists that drop down, right-click a folder to open it in a new tab, copy its path and so on.
- **Always ready:** closing the window keeps Tandem in the tray, so it opens at once. Quit from the tray icon or the Help menu.

Settings (Ctrl+,) also has **Start with Windows** and **Run as administrator**, both off at first. With administrator on, Windows asks each time you open Tandem after quitting it. Turn on both and it uses a scheduled task, so signing in doesn't ask. As administrator:

- Files and programs you open run without administrator rights, as long as Explorer is running. The console, addons, and the other entries Windows adds to the right-click menu keep them.
- Windows blocks dragging files in from programs without those rights, such as Explorer or a browser. Copy and paste works.
- Mapped network drives may be missing. Use the `\\server\share` path instead.

**Open folders from other programs** makes Tandem your file explorer: folders and drives opened from the desktop, the Start menu or other programs open here in a new tab, and so does Win+E. Explorer keeps the desktop, the taskbar, pages such as the Control Panel, and "Show in folder" in other programs. Turn it off before deleting Tandem.

Ctrl+K finds any command, tab or folder by name.

- `Tandem/addons/`: the addons, including find (by rules, also inside PDF and Office files), duplicates, synchronize, batch rename, picture conversion, archives (zip, 7z and more, with [7-Zip](https://www.7-zip.org/)), labels and Git. Files named `my-*.js` are ignored by git. See [ADDONS.md](Tandem/ADDONS.md).
- `Tandem/apps/`: bigger tools with windows of their own, for FFmpeg, HandBrake, pictures, organizing and translating names, yt-dlp and Pinterest. They need Python. See [their README](Tandem/apps/README.md).
- `Tandem/data/`: your settings, created on first run.
- `src/`: the C++ source.
- `tests/`: `run.ps1` runs the tests hidden, on throwaway files.

Addons run on Chakra, the JavaScript engine built into Windows. Microsoft no longer adds features to it.

## Build

Needs Windows 10 or 11, Visual Studio 2022 with C++, and CMake. The 3D view is built too if F3D 3 is installed with its `include` and `lib` folders, as in the zip.

```powershell
./build.ps1
```

If Tandem is running, an Update button appears on its toolbar a few seconds after a build. It starts the new version with the same tabs.

This creates `Tandem/Tandem.exe`, a single file with nothing to install. The search box needs [Everything](https://www.voidtools.com/), and starts it in the background if it isn't running. In big folders it also gives sizes and speeds up Find files; without it, the disk is read instead. Folders you exclude in Everything's options may be left out of both.

### Find look-alikes

This uses the `look` command of [this czkawka fork](https://github.com/WolfExplode/czkawka). Put these in a folder `look` beside `Tandem.exe`:

- `czkawka_cli.exe`, from `cargo build --release -p czkawka_cli --features look`
- `onnxruntime.dll` and `DirectML.dll`, from the NuGet packages Microsoft.ML.OnnxRuntime.DirectML (1.24 or later) and Microsoft.AI.DirectML
- `picture.onnx`, made from a CLIP ViT-L/14 model by czkawka's `misc/export_look_model.py`. The `words.onnx` and `words.txt` it makes are for descriptions
- For faces, `det_10g.onnx` as `faces.onnx` and `w600k_r50.onnx` as `face.onnx`, from [buffalo_l.zip](https://github.com/deepinsight/insightface/releases/tag/v0.7) of InsightFace. Its models are for non-commercial research only
