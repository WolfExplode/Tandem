"""Pinterest boards with gallery-dl: profiles, saved board lists and the download run.

Board lists are kept per profile (boards_<user>.txt) beside the settings.
"""

from __future__ import annotations

import json
import re
import shutil
import urllib.parse
from dataclasses import asdict, dataclass, field
from pathlib import Path
from typing import Callable, Optional

from console_out import ConsoleOut
from launching import arguments, report, settings_dir
from process_runner import ProcessRunner

OutputSink = Callable[[str, bool], None]

CONFIG_DIR = settings_dir("pinterest")
CONFIG_PATH = CONFIG_DIR / "settings.json"


@dataclass
class Settings:
    profiles: list[str] = field(default_factory=list)  # addresses such as https://www.pinterest.com/name/
    profile: int = 0
    board_url: str = ""
    output: str = ""  # gallery-dl adds pinterest\\<user>\\<board> below it
    firefox_cookies: bool = False


@dataclass
class JobResult:
    ok: bool
    summary: str


# ── settings ──────────────────────────────────────────────────────────────


def config_load_settings() -> Settings:
    s = Settings()
    try:
        data = json.loads(CONFIG_PATH.read_text(encoding="utf-8"))
        s.profiles = [str(p) for p in data.get("profiles") or []]
        s.profile = int(data.get("profile", 0))
        s.board_url = str(data.get("board_url", ""))
        s.output = str(data.get("output", ""))
        s.firefox_cookies = bool(data.get("firefox_cookies", False))
    except (OSError, ValueError, TypeError, AttributeError):
        pass
    if not 0 <= s.profile < len(s.profiles):
        s.profile = 0
    return s


def config_save_settings(settings: Settings) -> None:
    try:
        CONFIG_DIR.mkdir(parents=True, exist_ok=True)
        CONFIG_PATH.write_text(json.dumps(asdict(settings), indent=2) + "\n", encoding="utf-8")
    except OSError:
        pass


# ── boards ────────────────────────────────────────────────────────────────


def slug_from_url(url: str) -> str:
    last = url.strip().rstrip("/").split("/")[-1] or "user"
    return re.sub(r"[^\w\-]", "_", last)


def board_cache_path(profile_url: str) -> Path:
    return CONFIG_DIR / f"boards_{slug_from_url(profile_url)}.txt"


def is_board_url(line: str) -> bool:
    line = line.strip().lstrip("\ufeff")
    if not line or line.startswith("#") or "pinterest." not in line.lower() or "/pin/" in line:
        return False
    m = re.search(r"pinterest\.[^/]+/[^/]+/([^/?#]+)/?$", line)
    if not m:
        return False
    return m.group(1).lower() not in ("pins", "_created", "_saved", "search", "ideas")


def board_label(url: str) -> str:
    m = re.search(r"/([^/?#]+)/?$", url.strip())
    if not m:
        return url
    return urllib.parse.unquote(m.group(1).replace("+", " "))


def read_board_cache(profile_url: str) -> list[str]:
    path = board_cache_path(profile_url)
    if not path.is_file():
        return []
    out: list[str] = []
    seen: set[str] = set()
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        line = line.strip().lstrip("\ufeff")
        if is_board_url(line) and line not in seen:
            seen.add(line)
            out.append(line)
    return out


def profile_address(text: str) -> str:
    """A profile's full address from its name or address; "" if it is neither."""
    m = re.fullmatch(r"(?:https?://)?(?:[\w-]+\.)?pinterest\.[a-z.]+/([\w-]+)/?|@?([\w-]+)", text.strip(), re.I)
    return f"https://www.pinterest.com/{m.group(1) or m.group(2)}/" if m else ""


def board_rows(profile_url: str) -> list[tuple[str, str]]:
    """(label, url) rows for the board picker: whole profile first, then cached boards."""
    rows = [("All boards (entire profile)", profile_url)]
    rows += [(board_label(u), u) for u in read_board_cache(profile_url)]
    return rows


# ── gallery-dl ────────────────────────────────────────────────────────────


MISSING = "gallery-dl wasn't found on the PATH.\nInstall it with: pip install gallery-dl"


def resolve_gallery_dl() -> Optional[str]:
    return shutil.which("gallery-dl.exe") or shutil.which("gallery-dl")


def _cookie_args(cookies: bool) -> list[str]:
    return ["--cookies-from-browser", "firefox"] if cookies else []


def refresh_boards(url: str, cookies: bool, runner: ProcessRunner) -> JobResult:
    exe = resolve_gallery_dl()
    if not exe:
        return JobResult(False, MISSING)
    label = slug_from_url(url)
    found: list[str] = []

    def collect(line: str) -> None:
        if is_board_url(line) and line.strip() not in found:
            found.append(line.strip())

    runner.emit(f"Listing boards for {label}…", False)
    runner.run([exe, "-g", *_cookie_args(cookies), url], on_line=collect)
    if runner.cancelled:
        return JobResult(False, "Cancelled.")
    if not found:
        return JobResult(False, f"No board URLs found for {url}.\nCheck Firefox cookies, the network and "
                                "gallery-dl. The previous cache was kept.")
    CONFIG_DIR.mkdir(parents=True, exist_ok=True)
    board_cache_path(url).write_text("\n".join(found) + "\n", encoding="utf-8")
    return JobResult(True, f"Saved {len(found)} board(s) for {label}.")


def run_scrape(url: str, output: str, cookies: bool, runner: ProcessRunner) -> JobResult:
    exe = resolve_gallery_dl()
    if not exe:
        return JobResult(False, MISSING)
    if not output or not Path(output).is_dir():
        return JobResult(False, "Choose an existing folder to save into.")
    runner.emit(f"Saving under {output}", False)
    rc = runner.run([exe, "-d", output, *_cookie_args(cookies), url])
    if runner.cancelled:
        return JobResult(False, "Scrape cancelled.")
    return JobResult(rc == 0, "Scrape finished." if rc == 0 else f"gallery-dl exited with code {rc}.")


def run_repeat() -> int:
    """Scrape the board chosen last, printing to the console."""
    s = config_load_settings()
    if not s.profiles:
        print("Add a profile in the window first.")
        return 2
    out = ConsoleOut()
    result = run_scrape(s.board_url or s.profiles[s.profile], s.output, s.firefox_cookies, ProcessRunner(out.emit))
    out.emit(result.summary, tone="ok" if result.ok else "error")
    out.end()
    report("pinterest", "Scrape", result)
    return 0 if result.ok else 1


def run_cli(argv: list[str]) -> int:
    args = arguments("Download Pinterest boards with gallery-dl.").parse_args(argv)
    if args.repeat:
        return run_repeat()
    from pinterest_gui import run_gui

    run_gui()
    return 0
