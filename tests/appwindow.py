"""For apps.js: opens the Pictures window and writes what it lists to a file, until that says quit."""
import os
import sys
from pathlib import Path

APPS, out = Path(__file__).resolve().parent.parent / "Tandem" / "apps", Path(sys.argv[1])
sys.path[:0] = [str(APPS / "pictures"), str(APPS / "shared")]
from PySide6.QtCore import QTimer  # noqa: E402
import pictures_gui  # noqa: E402
import uikit as ui  # noqa: E402

real, last, timer = ui.ToolWindow.run_app, [None], None


def run_app(self):
    global timer

    def tick():
        if last[0] is not None and out.read_text(encoding="utf-8") == "quit":
            os._exit(0)
        if self.files.text() != last[0]:
            last[0] = self.files.text()
            out.write_text(last[0], encoding="utf-8")

    timer = QTimer()
    timer.timeout.connect(tick)
    timer.start(100)
    QTimer.singleShot(40000, lambda: os._exit(1))
    return real(self)


ui.ToolWindow.run_app = run_app
pictures_gui.run_gui()
