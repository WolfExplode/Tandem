"""Translate file names to English."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "shared"))
from launching import start  # noqa: E402

start("translate")
