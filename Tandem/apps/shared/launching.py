"""How Tandem and its apps talk to each other. The same for every app; Tandem's half is addons/apps.js.

Starting:  main.py [--gui | --repeat] [--only-list FILE] [--only-file PATH]... [--data DIR] [--look THEME,#ACCENT] [app options]
           --repeat runs the last job without a window. It never falls back to an older file list.
Handing over: an open window that isn't busy listens on the named pipe Tandem.App.<id> for
           {"paths": [...], "folder": "...", "page": "..."} and shows that selection.
           While a job runs nobody listens, so the next click opens a second window.
Results:   every finished job leaves a small JSON file in results_dir():
           {"tool", "title", "ok", "summary", "inputs", "files", "made", "renames"}
           files    what came out, to select
           made     the new files among them that can be thrown away without losing anything
           renames  [[from, to], ...] of files that were renamed or moved
           {"show": path} asks Tandem to go to a file or folder.
Settings:  in DIR/<id>, usually Tandem/data/apps/<id>. repeat.txt there says in words what --repeat would do.
"""

from __future__ import annotations

import argparse
import importlib
import json
import os
import subprocess
import sys
import tempfile
import time
import uuid
from pathlib import Path
from typing import Any, Iterable, Optional

APPS = Path(__file__).resolve().parent.parent
_connected = bool(os.environ.get("TANDEM_CONSOLE"))


def _option(name: str) -> str:
    """An option that is needed before the rest are read."""
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv[:-1] else ""


def settings_dir(app: str) -> Path:
    return Path(_option("--data") or APPS.parent / "data" / "apps") / app


def look() -> tuple[str, str]:
    """Tandem's theme (dark, black or light) and accent color."""
    theme, _, accent = _option("--look").partition(",")
    return theme or "dark", accent


def start(app: str) -> None:
    """What every main.py does: run_cli of <app>_logic decides between the window and a job without one."""
    for stream in (sys.stdin, sys.stdout, sys.stderr):
        if stream is not None and hasattr(stream, "reconfigure"):
            try:
                stream.reconfigure(encoding="utf-8")
            except (OSError, ValueError):
                pass
    try:
        code = importlib.import_module(app + "_logic").run_cli(sys.argv[1:])
    except ModuleNotFoundError as ex:
        print(f'This app needs the Python package "{ex.name}". Install what the apps use with:\n'
              f'  "{sys.executable}" -m pip install -r "{APPS / "requirements.txt"}"', file=sys.stderr)
        code = 3
    raise SystemExit(code)


def arguments(description: str) -> argparse.ArgumentParser:
    """A parser with the options every app understands."""
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument("--gui", action="store_true", help="Open the window (the default).")
    parser.add_argument("--repeat", action="store_true", help="Run the last job again, without a window.")
    parser.add_argument("--only-list", metavar="FILE", help="UTF-8 file with one path per line.")
    parser.add_argument("--only-file", action="append", default=[], metavar="PATH", help="One path. Can be repeated.")
    parser.add_argument("--data", metavar="DIR", help="Where the apps keep their settings.")
    parser.add_argument("--look", metavar="THEME,#ACCENT", help="Tandem's theme and accent color.")
    return parser


def free_path(path: Path, taken: Iterable[Path] = ()) -> Path:
    """path, or path with _1, _2 ... before the extension if something has that name already."""
    used = {os.path.normcase(os.fspath(p)) for p in taken}
    out, n = path, 0
    while out.exists() or os.path.normcase(os.fspath(out)) in used:
        n += 1
        out = path.with_name(f"{path.stem}_{n}{path.suffix}")
    return out


def pipe_name(tool: str) -> str:
    return os.environ.get("TANDEM_APP_PIPE_PREFIX", "") + "Tandem.App." + tool  # the prefix keeps tests apart


def results_dir() -> Path:
    return Path(tempfile.gettempdir()) / "tandem-app-results"


def connect() -> None:
    """Tandem has sent this window something, so it wants to hear the results."""
    global _connected
    _connected = True


def remember(config_dir: Path, title: str) -> None:
    try:
        config_dir.mkdir(parents=True, exist_ok=True)
        (config_dir / "repeat.txt").write_text(title, encoding="utf-8")
    except OSError:
        pass


def report(tool: str, title: str, result: Any, inputs: Iterable[Any] = ()) -> None:
    """Tell Tandem how a job went. Does nothing when something else started the app."""
    if not _connected:
        return

    def existing(name: str) -> list[str]:
        return [os.fspath(p) for p in getattr(result, name, None) or [] if Path(p).exists()]

    data = {
        "tool": tool,
        "title": title,
        "ok": bool(getattr(result, "ok", False)),
        "summary": str(getattr(result, "summary", "") or getattr(result, "message", "")),
        "inputs": [os.fspath(p) for p in inputs],
        "files": existing("files"),
        "made": existing("made"),
        "renames": [[os.fspath(a), os.fspath(b)] for a, b in getattr(result, "renames", None) or []],
    }
    _send(data)


def show_in_tandem(path: str) -> None:
    """Go to a file or folder in Tandem, starting it if needed."""
    _send({"show": path})
    exe = APPS.parent / "Tandem.exe"
    if exe.is_file() and "TANDEM_APP_PIPE_PREFIX" not in os.environ:  # not from a test
        subprocess.Popen([str(exe)])  # brings the running one forward


def _send(data: dict) -> None:
    try:
        folder = results_dir()
        folder.mkdir(parents=True, exist_ok=True)
        name = f"{time.time_ns()}-{uuid.uuid4().hex[:6]}"
        part = folder / (name + ".part")
        part.write_text(json.dumps(data, ensure_ascii=False), encoding="utf-8")
        part.replace(folder / (name + ".json"))  # so that it is never read half-written
    except OSError:
        pass


def read_message(raw: bytes) -> Optional[dict]:
    try:
        data = json.loads(raw.decode("utf-8"))
    except ValueError:
        return None
    if not isinstance(data, dict):
        return None
    paths = data.get("paths")
    return {
        "paths": [p for p in paths if isinstance(p, str)] if isinstance(paths, list) else [],
        "folder": str(data.get("folder") or ""),
        "page": str(data.get("page") or ""),
    }
