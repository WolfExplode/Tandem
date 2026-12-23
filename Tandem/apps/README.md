# Tandem's apps

Bigger tools that work better in a window of their own. They are Python programs, connected to Tandem by [addons/apps.js](../addons/apps.js).

| App | For | Also needs |
|---|---|---|
| FFmpeg | Convert, cut, rotate, merge, covers, audio, frames | [FFmpeg](https://ffmpeg.org/) |
| HandBrake | Encode videos in one go | HandBrakeCLI, from [HandBrake](https://handbrake.fr/) |
| Pictures | Convert and resize, including JPEG XL and DDS | [ImageMagick 7](https://imagemagick.org/); optionally cjxl and texconv |
| Organize | Tag, clean up, match, transfer and compare names | |
| Translate | Translate file names | An API key for DeepSeek or Kimi |
| yt-dlp | Download the address on the clipboard | FFmpeg |
| Pinterest | Download boards with gallery-dl | |

Install [Python](https://www.python.org/) 3.10 or later, then what they use:

```powershell
python -m pip install -r Tandem/apps/requirements.txt
```

They look for other programs on the PATH. Pictures also lets you choose the folders.

## Using them

- **Click** a button to open the app with the selected files. If its window is open and not busy, that window takes the new selection.
- **Ctrl+click** repeats the app's last job on the selection, without a window.
- **Right-click** files for both, under Apps.
- When a job ends, Tandem says how it went and selects the new files. Ctrl+Z removes them. "Undo the last renames by an app" (Ctrl+K) puts names back.

Colors follow Tandem's theme when a window opens. Settings are in `data/apps`. The Translate key is stored there as plain text.

## Adding one

1. Copy the `main.py` of another app to `apps/<id>/main.py` and change the name in it.
2. Write `<id>_logic.py` with a `run_cli(argv)`. Start its options with `launching.arguments()`, keep settings in `launching.settings_dir("<id>")`, and call `launching.report()` when a job without a window ends.
3. Build the window with `uikit.ToolWindow`, and call `uikit.create_app("<id>", color)` first. Jobs started through `uikit.JobHost` are reported for you. Set `on_receive` to take a new selection.
4. Add a line to `addons/apps.js`.

What passes between Tandem and an app is described at the top of [shared/launching.py](shared/launching.py).
