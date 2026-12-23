"""The window of the Pinterest app."""

from __future__ import annotations

from pathlib import Path
from typing import Optional

from launching import remember, show_in_tandem
from pinterest_logic import (
    CONFIG_DIR,
    Settings,
    board_rows,
    config_load_settings,
    config_save_settings,
    profile_address,
    refresh_boards,
    run_scrape,
    slug_from_url,
)
from process_runner import ProcessRunner

import uikit as ui
from uikit import icons

ACCENT = "#F43F5E"


class PinterestWindow(ui.ToolWindow):
    def __init__(self, settings: Settings):
        self.settings = settings
        self._runner: Optional[ProcessRunner] = None
        console = ui.ConsolePanel(placeholder="Pick a profile and board, then Scrape. gallery-dl output streams here.")
        super().__init__(
            title="Pinterest",
            tagline="Board downloader",
            glyph=icons.IMAGE,
            config_dir=CONFIG_DIR,
            console=console,
            size=(1120, 720),
        )
        self.jobs = ui.JobHost(self, console)
        self.scrape_btn = ui.button("Scrape", "primary", icons.DOWNLOAD, "Download the chosen board (Ctrl+Enter).",
                                    self.scrape, min_width=120)
        self.jobs.lock_while_running(self.scrape_btn)
        self.header_actions.addWidget(self.scrape_btn)
        self.add_page("scrape", "Scrape", icons.IMAGE, self._build(), overline="Profile & board", on_run=self.scrape)
        self.on_close = self._save
        self._fill_profiles(settings.profile)
        self._fill_boards(settings.board_url)
        self.profile.currentIndexChanged.connect(lambda _: self._fill_boards())

    def _build(self):
        s = self.settings
        self.profile = ui.combo([])
        remove = ui.button("Remove", "ghost", icons.DELETE, "Take this profile off the list.", self.remove_profile)
        self.new_profile = ui.line_edit("", "Name or address of a profile")
        self.new_profile.returnPressed.connect(self.add_profile)
        add = ui.button("Add", "secondary", icons.ADD, "Add this profile to the list.", self.add_profile)
        self.board = ui.combo([], tip="Boards come from a saved list; Refresh fetches it again.")
        refresh = ui.button("Refresh boards", "secondary", icons.REFRESH, "Ask gallery-dl for this profile's boards.",
                            self.refresh)
        self.jobs.lock_while_running(refresh, remove, add)
        self.cookies = ui.OptionRow("Use Firefox cookies", "--cookies-from-browser firefox (needed for private "
                                                           "boards).", s.firefox_cookies)
        self.output = ui.PathField(s.output, placeholder="Folder to save into", title="Folder for the pictures")
        show = ui.button("Show", "ghost", icons.FOLDER, "Go to this folder in Tandem.",
                         lambda: show_in_tandem(self.output.value()) if self.output.value() else None)

        def line(main, *rest):
            r = ui.row(main, *rest)
            r.setStretch(0, 1)
            return r

        what = ui.Card("What to download", "", icons.IMAGE)
        what.add(ui.field("Profile", line(self.profile, remove)))
        what.add(ui.field("Another profile", line(self.new_profile, add)))
        what.add(ui.field("Board", line(self.board, refresh)))
        what.add(self.cookies)
        where = ui.Card("Where to save", "gallery-dl adds pinterest\\<user>\\<board> under this folder.", icons.FOLDER)
        where.add(ui.field("Folder", line(self.output, show)))
        return ui.page(what, where)

    # ── profiles ───────────────────────────────────────────────────────────
    def _fill_profiles(self, index: int = 0) -> None:
        self.profile.blockSignals(True)
        self.profile.clear()
        for url in self.settings.profiles:
            self.profile.addItem(slug_from_url(url), url)
        self.profile.setCurrentIndex(index if index < self.profile.count() else 0)
        self.profile.blockSignals(False)

    def add_profile(self) -> None:
        url = profile_address(self.new_profile.text())
        if not url:
            self.toast("Type a profile's name or address")
            return
        if url not in self.settings.profiles:
            self.settings.profiles.append(url)
        self.new_profile.clear()
        self._fill_profiles(self.settings.profiles.index(url))
        self._fill_boards()
        self._save_settings()

    def remove_profile(self) -> None:
        url = self.profile.currentData()
        if url:
            self.settings.profiles.remove(url)
            self._fill_profiles()
            self._fill_boards()
            self._save_settings()

    def _fill_boards(self, select_url: str = "") -> None:
        self.board.clear()
        url = self.profile.currentData()
        for label, board in board_rows(url) if url else []:
            self.board.addItem(label, board)
        if select_url:
            self.board.setCurrentIndex(max(0, self.board.findData(select_url)))

    # ── running ────────────────────────────────────────────────────────────
    def _collect(self) -> Settings:
        return Settings(
            profiles=self.settings.profiles,
            profile=max(0, self.profile.currentIndex()),
            board_url=self.board.currentData() or "",
            output=self.output.value(),
            firefox_cookies=self.cookies.isChecked(),
        )

    def _save_settings(self) -> None:
        self.settings = self._collect()
        config_save_settings(self.settings)

    def _start(self, title: str, fn, on_done=None) -> None:
        self._save_settings()
        settings = self.settings

        def job(emit):
            self._runner = ProcessRunner(emit)
            return fn(settings, self._runner)

        self.jobs.start(title, job, cancel=lambda: self._runner.cancel() if self._runner else None, on_done=on_done)

    def refresh(self) -> None:
        url, current = self.profile.currentData(), self.board.currentData() or ""
        if not url:
            self.toast("Add a profile first")
            return
        self._start(f"Refresh boards · {slug_from_url(url)}", lambda s, r: refresh_boards(url, s.firefox_cookies, r),
                    on_done=lambda _: self._fill_boards(current))

    def scrape(self) -> None:
        url = self.board.currentData()
        if not url:
            self.toast("Add a profile first")
            return
        if not self.output.value() or not Path(self.output.value()).is_dir():
            self.toast("Choose a folder to save into")
            return
        remember(CONFIG_DIR, f"Scrape {self.board.currentText()} of {self.profile.currentText()}")
        self._start(f"Scrape · {self.board.currentText()}", lambda s, r: run_scrape(url, s.output, s.firefox_cookies, r))

    def _save(self) -> None:
        if self.jobs.is_running() and self._runner is not None:
            self._runner.cancel()
            self.jobs.runner.wait(3.0)
        self._save_settings()


def run_gui() -> None:
    ui.create_app("pinterest", ACCENT)
    win = PinterestWindow(config_load_settings())
    win.restore_ui()
    win.run_app()
