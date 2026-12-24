// Tabs that belong to addons: each holds one list, such as the assets of the library. The addon fills it and keeps it up to date.
// Everything else about it works as in a folder: selecting, dragging, sorting, the details. Included by main.cpp.
#pragma once

Place ListPlace(const wstring& key) { for (int i = 0; i < DOCKS; i++) for (int k = 0; k < (int)P[i].tabs.size(); k++) if (P[i].tabs[k]->owner == key) return { i, k }; return {}; }
void OpenList(const wstring& key, const wstring& title, const wstring& dock, bool front) {
    Place w = ListPlace(key);
    if (!w) {
        auto t = std::make_unique<Tab>();
        t->owner = key; t->results = title; t->fresh = true;
        ApplyView(*t);
        w.dock = HomeOf(key, dock.empty() ? kDockIds[act <= MID2 ? act : solo] : dock);
        w.tab = (int)P[w.dock].tabs.size();
        P[w.dock].tabs.push_back(std::move(t));
        front = front || w.tab == 0;
        if (!front) AskFill(key, false);  // otherwise coming into view does
    }
    if (front) { OpenDock(w.dock); Use(w.dock); SetTab(P[w.dock], w.tab); Layout(); FolderPicked(); }
    Redraw();
    SaveSoon();
}
void CloseList(const wstring& key) {
    Place w = ListPlace(key);
    if (!w) return;
    EndEdit(false);
    bool keys = GetFocus() == P[w.dock].list;
    *P[w.dock].tabs[w.tab]->stop = true;
    TakeTab(w.dock, w.tab);
    FixAct();
    if (P[w.dock].tabs.empty()) Layout(); else SetTab(P[w.dock], P[w.dock].cur);
    TidyGroups();
    Layout();
    if (keys) FocusHome();
    SaveSoon();
}
void FillList(const wstring& key, vector<Entry> v, vector<wstring> groups, bool keep) {
    Place w = ListPlace(key);
    if (!w) return;
    Pane& p = P[w.dock];
    Tab& t = *p.tabs[w.tab];
    if (!keep) { t.scroll = 0; for (auto& e : t.items) e.sel = false; }
    t.fresh = !Refill(p, t, std::move(v), std::move(groups));
    if (t.fresh || (t.sort == C_NAME && !t.desc && t.groupBy < 0)) return;
    t.fixed = false;  // in the order the user chose instead
    if (&t == &p.t()) Load(p, t);
}
