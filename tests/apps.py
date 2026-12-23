"""Tests the apps in Tandem/apps by themselves: jobs without a window on small files, and every window off screen.
Usage: apps.py WORK [PART]. Without PART it runs them all side by side. Needs ffmpeg, HandBrakeCLI, ImageMagick and apps/requirements.txt."""
import functools
import http.server
import importlib
import json
import os
import shutil
import subprocess
import sys
import threading
import time
from pathlib import Path

APPS = Path(__file__).resolve().parent.parent / "Tandem" / "apps"
WINDOWS = {"ffmpeg": ("FFmpegWindow", "files"), "handbrake": ("HandBrakeWindow", "files"), "pictures": ("PicturesWindow", "files"), "organize": ("OrganizeWindow", "sources"),
           "translate": ("TranslateWindow", "inputs"), "ytdlp": ("YtDlpWindow", None), "pinterest": ("PinterestWindow", None)}
PARTS = ["video", "encode", "images", "names", "download"] + ["window " + a for a in WINDOWS]
W = Path(os.path.abspath(sys.argv[1]))
bad = 0


def ok(name, good, got=""):
    global bad
    bad += not good
    print(("\nok    " if good else "\nFAIL  ") + name + ("" if good else f"   got: {got}"), flush=True)


if len(sys.argv) < 3:
    shutil.rmtree(W, ignore_errors=True)
    W.mkdir(parents=True)
    jobs = [subprocess.Popen([sys.executable, "-B", __file__, str(W / p.replace(" ", "-")), p], stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             encoding="utf-8", errors="replace", env=dict(os.environ, PYTHONUTF8="1")) for p in PARTS]
    for p, j in zip(PARTS, jobs):
        try:
            text, _ = j.communicate(timeout=80)
        except subprocess.TimeoutExpired:
            j.kill()
            text = f"FAIL  {p}: didn't finish"
        lines = [x for x in text.splitlines() if x.strip() and (j.returncode or x[:6] in ("ok    ", "skip  "))]  # what the apps print only matters when something failed
        print("\n".join(lines) + (f"\nFAIL  {p} stopped with {j.returncode}" if j.returncode and "FAIL" not in text else ""), flush=True)
        bad += bool(j.returncode)
    print(f"{bad} parts FAILED" if bad else "ALL PASSED")
    raise SystemExit(bool(bad))

part, _, only = sys.argv[2].partition(" ")
F, TEMP, DATA = W / "f", W / "temp", W / "data"
for d in (F, TEMP, DATA):
    d.mkdir(parents=True, exist_ok=True)
os.environ.update(TEMP=str(TEMP), TMP=str(TEMP), TANDEM_CONSOLE="1", PYTHONDONTWRITEBYTECODE="1", TANDEM_APP_PIPE_PREFIX=f"test{os.getpid()}.")


def settings(app, **values):
    (DATA / app).mkdir(exist_ok=True)
    (DATA / app / "settings.json").write_text(json.dumps(values), encoding="utf-8")


def run(app, *args):
    return subprocess.run([sys.executable, str(APPS / app / "main.py"), *map(str, args), "--data", str(DATA)], capture_output=True, encoding="utf-8", stdin=subprocess.DEVNULL, timeout=60)


def results():
    out = []
    for p in sorted((TEMP / "tandem-app-results").glob("*.json")):
        out.append(json.loads(p.read_text(encoding="utf-8")))
        p.unlink()
    return out


def ffmpeg(*args):
    subprocess.run(["ffmpeg", "-nostdin", "-v", "error", "-y", *map(str, args)], check=True, stdin=subprocess.DEVNULL)


def video(name):
    ffmpeg("-f", "lavfi", "-i", "testsrc=size=320x240:rate=10:duration=2", "-f", "lavfi", "-i", "sine=duration=2", "-shortest", F / name)


def names(paths):
    return [Path(p).name for p in paths]


def tail(r):
    return (r.stdout + r.stderr)[-600:]


def one(paths):
    return [x for p in paths for x in ("--only-file", p)]


def magick_folder():
    """From the PATH, or the one chosen in Tandem on this PC."""
    own, found = APPS.parent / "data" / "apps" / "pictures" / "settings.json", shutil.which("magick")
    return str(Path(found).parent) if found else json.loads(own.read_text(encoding="utf-8")).get("magick_bin_dir", "") if own.is_file() else ""


MAGICK = magick_folder()

if part == "video":
    for n in ("a.mp4", "b.mp4", "c.mp4"):
        video(n)
    for n in ("output.mp4", "a_frames.mp4"):
        (F / n).write_text("mine")
    before = (F / "a.mp4").read_bytes()
    settings("ffmpeg", last_action="trimstart", cut_start="0", cut_end="1", files_text=str(F / "a.mp4"))
    r = run("ffmpeg", "--repeat")
    ok("a repeat without a selection leaves last time's files alone", r.returncode == 2 and (F / "a.mp4").read_bytes() == before, tail(r))
    r, x = run("ffmpeg", "--action", "mergevid", *one([F / "a.mp4", F / "b.mp4"])), results()
    ok("merging keeps an existing output.mp4", (F / "output.mp4").read_text() == "mine" and x and names(x[0]["made"]) == ["output_1.mp4"], (tail(r), x))
    r, x = run("ffmpeg", "--action", "framesample", *one([F / "a.mp4"])), results()
    ok("extracting frames keeps an existing file", (F / "a_frames.mp4").read_text() == "mine" and x and x[0]["ok"], (tail(r), x))
    r, x = run("ffmpeg", "--action", "trimstart", *one([F / "a.mp4"])), results()
    ok("cutting in place offers nothing to throw away", r.returncode == 0 and x and x[-1]["made"] == [] and (F / "a.mp4").read_bytes() != before, (tail(r), x))
    r, x = run("ffmpeg", "--action", "convert", *one([F / "c.mp4"])), results()
    ok("converting reports what it made", x and x[0]["ok"] and len(x[0]["made"]) == 1 and names(x[0]["inputs"]) == ["c.mp4"], (tail(r), x))
    ok("and leaves no temporary files", not [p for d in (F, TEMP) for p in d.rglob("*tandem_*")], list(TEMP.rglob("*")))

if part == "encode":
    video("m.mkv")
    for n in ("m.mp4", "bad.mkv", "bad.mp4"):
        (F / n).write_text("mine")
    settings("handbrake", video_encoder="x265", output_format="mp4", replace_original=True, frame_range_start="0", frame_range_end="1", frame_range_unit="seconds")
    r, x = run("handbrake", "--repeat", *one([F / "m.mkv"])), results()
    ok("encoding keeps an existing neighbor", (F / "m.mp4").read_text() == "mine" and (F / "m_1.mp4").is_file(), tail(r))
    ok("a range never replaces the original", (F / "m.mkv").is_file() and x and names(x[0]["made"]) == ["m_1.mp4"], (tail(r), x))
    r, x = run("handbrake", "--repeat", *one([F / "bad.mkv"])), results()
    ok("a failed encode leaves the neighbor", r.returncode == 1 and (F / "bad.mp4").read_text() == "mine" and x and not x[0]["ok"] and not x[0]["files"], (tail(r), x))

if part == "images":
    if not MAGICK:
        print("skip  images: no ImageMagick")
        raise SystemExit
    for e in ("jpg", "bmp"):
        ffmpeg("-f", "lavfi", "-i", "testsrc=size=64x64", "-frames:v", "1", F / f"p.{e}")
    (F / "p.png").write_text("mine")
    settings("pictures", magick_bin_dir=MAGICK, output_format="png")
    r, x = run("pictures", "--repeat", *one([F / "p.jpg", F / "p.bmp"])), results()
    ok("two pictures and an old file keep their own names", (F / "p.png").read_text() == "mine" and x and sorted(names(x[0]["made"])) == ["p_1.png", "p_2.png"], (tail(r), x))
    settings("pictures", magick_bin_dir=MAGICK, output_format="png", last_action="resize", replace_source=True, resize_width="32")
    r = run("pictures", "--repeat", *one([F / "p.jpg"]))
    ok("a repeat resizes when that was last, and keeps the source", (F / "p.jpg").is_file() and (F / "p_resized.jpg").is_file(), tail(r))
    settings("pictures", magick_bin_dir=MAGICK, output_format="png", files_text=str(F / "p.jpg"))
    ok("a repeat without a selection does nothing", run("pictures", "--repeat").returncode == 2)

if part == "names":
    (F / "song [NQ].mp4").touch()
    settings("organize", last_action="bracket-untag", last_mode="apply", bracket_tag_text="HD", source=str(W))
    r, x = run("organize", "--repeat", "--apply", *one([F / "song [NQ].mp4"])), results()
    ok("repeating Remove tags removes tags", (F / "song.mp4").is_file() and x and [names(p) for p in x[0]["renames"]] == [["song [NQ].mp4", "song.mp4"]], (tail(r), x))
    settings("organize", last_action="bracket-tag", last_mode="apply", bracket_tag_text="HD", source=str(F))
    r = run("organize", "--repeat", "--apply")
    ok("a repeat without a selection renames nothing", r.returncode == 2 and names(F.iterdir()) == ["song.mp4"], (names(F.iterdir()), tail(r)))
    ok("Pinterest asks for a profile first", run("pinterest", "--repeat").returncode == 2)

if part == "download":
    ffmpeg("-f", "lavfi", "-i", "testsrc=size=64x64:duration=1", W / "clip.mp4")
    sys.argv = [sys.argv[0], "--data", str(DATA)]
    sys.path[:0] = [str(APPS / "ytdlp"), str(APPS / "shared")]
    import ytdlp_logic as y

    class Quiet(http.server.SimpleHTTPRequestHandler):
        def log_message(self, *args):
            pass

    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=str(W)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    log = []
    for made in (1, 0):
        r = y.run_download(f"http://127.0.0.1:{server.server_port}/clip.mp4", str(F), y.Settings(audio=False, date_prefix=False), "--ignore-config", y.Runner(lambda t, _: log.append(t)))
        ok("a download is reported as new" if made else "a file that was there already isn't", r.ok and (len(r.files), len(r.made)) == (1, made), (len(r.files), len(r.made), log[-6:]))
        for p in F.iterdir():
            subprocess.run(["powershell", "-NoProfile", "-Command", "(Get-Item -LiteralPath $env:P).CreationTime='2020-01-01'"], env=dict(os.environ, P=str(p)))

if part == "window":
    os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
    cls, listed = WINDOWS[only]
    sys.argv = [sys.argv[0], "--data", str(DATA), "--look", os.environ.get("TANDEM_LOOK", "dark,#4DB8A8")]
    sys.path[:0] = [str(APPS / only), str(APPS / "shared")]
    from PySide6.QtCore import QTimer
    from PySide6.QtGui import QImage
    from PySide6.QtWidgets import QApplication

    if only == "pictures":
        settings("pictures", magick_bin_dir=MAGICK, output_format="png")
    gui = importlib.import_module(only + "_gui")
    import launching
    import uikit as ui

    pics = []
    for i in range(6):
        im = QImage(1500, 1500, QImage.Format_RGB32)
        im.fill(0x336699 + i)
        pics.append(str(F / f"pic {i} é.bmp"))
        im.save(pics[-1])

    def wait(f, seconds=10):
        end = time.time() + seconds
        while time.time() < end:
            if f():
                return True
            QApplication.processEvents()
            time.sleep(.01)
        return False

    def send(message):
        """What Tandem does. From a thread, as the window has to answer."""
        got = []

        def work():
            try:
                with open("\\\\.\\pipe\\" + launching.pipe_name(only), "wb", buffering=0) as h:
                    h.write(json.dumps(message).encode())
                got.append(True)
            except OSError:
                got.append(False)

        t = threading.Thread(target=work)
        t.start()
        wait(lambda: not t.is_alive())
        return got == [True]

    def check():
        global bad
        try:
            w = next(x for x in QApplication.topLevelWidgets() if isinstance(x, getattr(gui, cls)))
            message = {"paths": pics, "folder": str(F), "page": "timelapse" if only == "ffmpeg" else ""}
            ok(only + ": an open window listens", send(message))
            if listed:
                ok(only + ": it takes the selection", wait(lambda: getattr(w, listed).paths() == pics), getattr(w, listed).paths())
            if only == "ffmpeg":
                ok(only + ": and opens the page asked for", w.current_page() == "timelapse", w.current_page())
            if only == "ytdlp":
                ok(only + ": it takes the folder", wait(lambda: w.dest.value() == str(F)), w.dest.value())
            if only == "pictures" and MAGICK:
                w.convert()
                ok(only + ": a busy window doesn't listen", not send(message))
                ok(only + ": the job ends", wait(lambda: not w.jobs.is_running(), 40))
                ok(only + ": then it listens again", send({"paths": [], "folder": str(F)}))
                x = results()
                ok(only + ": Tandem is told", len(x) == 1 and x[0]["ok"] and len(x[0]["made"]) == 6 and x[0]["inputs"] == pics, (x, w.console.view.toPlainText()[-500:]))
            if only == "organize":
                w.tag.setText("T")
                w.apply("tag")
                ok(only + ": tagging follows the files", wait(lambda: all("[T]" in p for p in w.sources.paths())), w.sources.paths())
                wait(lambda: not w.jobs.is_running())
                x = results()
                ok(only + ": Tandem is told the renames", any(len(r["renames"]) == 6 for r in x), x)
            if only == "pinterest":
                w.new_profile.setText("@someone")
                w.add_profile()
                saved = json.loads((DATA / only / "settings.json").read_text(encoding="utf-8"))
                ok(only + ": a profile can be added", w.profile.currentText() == "someone" and saved["profiles"] == ["https://www.pinterest.com/someone/"], saved)
            wait(lambda: False, .3)
            w.grab().save(str(W / f"{only}.png"))
            w.close()
            ok(only + ": its settings stay in the data folder", (DATA / only).is_dir())
        except Exception as ex:
            ok(only + ": no error", False, repr(ex))
        sys.stdout.flush()
        os._exit(bool(bad))

    real = ui.ToolWindow.run_app

    def run_app(self):
        QTimer.singleShot(400, check)
        return real(self)

    ui.ToolWindow.run_app = run_app
    gui.run_gui()

raise SystemExit(bool(bad))
