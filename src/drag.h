// Dragging files out of the lists, and dropping onto them and the tabs. Included by main.cpp.
#pragma once

struct DropSource : IDropSource {
    LONG n = 1;
    STDMETHODIMP QueryInterface(REFIID r, void** o) override { if (r == IID_IUnknown || r == IID_IDropSource) { *o = this; AddRef(); return S_OK; } *o = nullptr; return E_NOINTERFACE; }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&n); }
    STDMETHODIMP_(ULONG) Release() override { LONG c = InterlockedDecrement(&n); if (!c) delete this; return c; }
    STDMETHODIMP QueryContinueDrag(BOOL esc, DWORD k) override { return esc ? DRAGDROP_S_CANCEL : (k & (MK_LBUTTON | MK_RBUTTON)) ? S_OK : DRAGDROP_S_DROP; }
    STDMETHODIMP GiveFeedback(DWORD) override { return DRAGDROP_S_USEDEFAULTCURSORS; }
    virtual ~DropSource() {}
};
int HitItem(Pane& p, POINT q);
// Real files dragged from a file manager. Browsers and mail programs offer temporary ones, which Windows has to handle.
vector<wstring> ShellFiles(IDataObject* d) {
    vector<wstring> r;
    FORMATETC f{ CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL }, own{ (CLIPFORMAT)RegisterClipboardFormatW(CFSTR_SHELLIDLIST), nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    STGMEDIUM m{};
    if (d->QueryGetData(&own) != S_OK || FAILED(d->GetData(&f, &m))) return r;
    auto h = (HDROP)m.hGlobal;
    for (UINT i = 0, n = DragQueryFileW(h, ~0u, nullptr, 0); i < n; i++) { wstring s(DragQueryFileW(h, i, nullptr, 0), 0); DragQueryFileW(h, i, s.data(), (UINT)s.size() + 1); r.push_back(s); }
    ReleaseStgMedium(&m);
    return r;
}
// Hands drops to the shell's own handler for the folder under the mouse, so every source works.
struct DropTarget : IDropTarget {
    LONG n = 1;
    int pane;
    Com<IDataObject> data;
    Com<IDropTarget> to;
    wstring dir;
    DWORD keys = 0;
    ULONGLONG over = 0;  // hovering over a tab opens it after a moment
    int overTab = -1;
    vector<wstring> names;  // what is being dragged over the main window
    vector<wstring> dirs;  // the folders among them, looked up the first time they are over the tabs
    bool knowDirs = false;
    explicit DropTarget(int i) : pane(i) {}
    virtual ~DropTarget() {}
    STDMETHODIMP QueryInterface(REFIID r, void** o) override { if (r == IID_IUnknown || r == IID_IDropTarget) { *o = this; AddRef(); return S_OK; } *o = nullptr; return E_NOINTERFACE; }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&n); }
    STDMETHODIMP_(ULONG) Release() override { LONG c = InterlockedDecrement(&n); if (!c) delete this; return c; }
    static int TabUnder(POINTL at, int& pi) {
        POINT q{ at.x, at.y };
        ScreenToClient(wnd, &q);
        for (pi = 0; pi < 2; pi++) if (dual || pi == act) for (int i = 0; i < (int)P[pi].tabRects.size() && i < (int)P[pi].tabs.size(); i++) if (PtInRect(&P[pi].tabRects[i], q)) return i;
        pi = 0;
        return -1;
    }
    void Aim(DWORD k, POINTL at, DWORD* fx) {
        if (k & (MK_LBUTTON | MK_RBUTTON)) keys = k;
        int pi = pane, tab = pane < 0 ? TabUnder(at, pi) : -1;
        wstring under;  // a folder drawn on the main window: a crumb or a button on a toolbar
        if (pane < 0) {
            POINT q{ at.x, at.y };
            ScreenToClient(wnd, &q);
            BarAimed a = AimBar(q, true);
            if (a.bar >= 0 && a.into >= 0) {
                const J& it = barsJ.a[a.bar][L"items"].at(a.into);
                wstring p = Expand(it[L"path"].str());
                if (it[L"type"].str() == L"path") under = p;
            }
            bool was = barDrop.on;
            barDrop.on = a.bar >= 0 && !names.empty();
            barDrop.aim = a;
            barDrop.text = !barDrop.on ? L"" : !under.empty() ? L"Into " + PathName(under) : a.into >= 0 ? L"Add to " + FaceOf(barsJ.a[a.bar][L"items"].at(a.into)).label : L"Add to " + barsJ.a[a.bar][L"name"].str(L"the toolbar");
            if (was || barDrop.on) InvalidateRect(wnd, nullptr, FALSE);
            if (barDrop.on && under.empty()) { if (to) to->DragLeave(); to.Reset(); dir.clear(); *fx = *fx & DROPEFFECT_LINK ? DROPEFFECT_LINK : DROPEFFECT_COPY; return; }
            bool strip = false;
            for (int i = 0; i < 2; i++) strip = strip || ((dual || i == act) && PtInRect(&P[i].tabsR, q));
            if (strip && !knowDirs) { knowDirs = true; for (auto& n : names) if (wstring d = IsDir(n) ? n : LinkedFolder(n); !d.empty()) dirs.push_back(d); }
            if (AimNewTabs(q, strip ? (int)dirs.size() : 0)) { overTab = -1; if (to) to->DragLeave(); to.Reset(); dir.clear(); *fx = *fx & DROPEFFECT_LINK ? DROPEFFECT_LINK : *fx & DROPEFFECT_COPY; return; }
            for (auto z = zones.rbegin(); under.empty() && z != zones.rend(); ++z) if (PtInRect(&z->r, q)) { under = z->drop; break; }
            int id = tab < 0 ? -1 : pi * 1000 + tab;
            if (id != overTab) { overTab = id; over = GetTickCount64(); }
            else if (id >= 0 && P[pi].cur != tab && GetTickCount64() - over > 600) SetTab(P[pi], tab);
        }
        Pane& p = P[pi];
        Tab& t = p.t();
        POINT q{ at.x, at.y };
        ScreenToClient(p.list, &q);
        int v = pane < 0 ? -1 : HitItem(p, q);
        if (v >= 0 && (t.bin || !t.items[t.vis[v]].isDir())) v = -1;
        if (v >= 0 && t.items[t.vis[v]].sel && GetCapture() == p.list) v = -1;
        wstring want = v >= 0 ? Full(t, t.items[t.vis[v]]) : t.results.empty() ? t.path : L"";
        if (pane < 0) want = !under.empty() ? under : tab < 0 ? L"" : p.tabs[tab]->path;
        if (p.drop != v) { p.drop = v; InvalidateRect(p.list, nullptr, FALSE); }
        if (want != dir || !to) {
            if (to) to->DragLeave();
            to.Reset();
            dir = want;
            Com<IShellItem> it;
            if (!want.empty() && SUCCEEDED(SHCreateItemFromParsingName(want.c_str(), nullptr, IID_PPV_ARGS(&it)))) it->BindToHandler(nullptr, BHID_SFUIObject, IID_PPV_ARGS(&to));
            if (to) { DWORD e = *fx; if (FAILED(to->DragEnter(data.Get(), k, at, &e))) to.Reset(); }
        }
        if (to) to->DragOver(k, at, fx); else *fx = DROPEFFECT_NONE;
    }
    STDMETHODIMP DragEnter(IDataObject* d, DWORD k, POINTL at, DWORD* fx) override { data = d; to.Reset(); names = pane < 0 ? ShellFiles(d) : vector<wstring>(); dirs.clear(); knowDirs = false; Aim(k, at, fx); return S_OK; }
    STDMETHODIMP DragOver(DWORD k, POINTL at, DWORD* fx) override { Aim(k, at, fx); return S_OK; }
    STDMETHODIMP DragLeave() override { if (to) to->DragLeave(); to.Reset(); data.Reset(); Clear(); return S_OK; }
    void Clear() { overTab = -1; if (barDrop.on || (pane < 0 && tabDrop.on)) { barDrop.on = tabDrop.on = false; InvalidateRect(wnd, nullptr, FALSE); } if (pane >= 0) { P[pane].drop = -1; InvalidateRect(P[pane].list, nullptr, FALSE); } }
    STDMETHODIMP Drop(IDataObject* d, DWORD k, POINTL at, DWORD* fx) override {
        Aim(k, at, fx);
        if (barDrop.on && dir.empty()) { DropMarks(ShellFiles(d), barDrop.aim); data.Reset(); Clear(); return S_OK; }
        if (pane < 0 && tabDrop.on) { int pi = tabDrop.pane; Landing land = tabDrop.land; data.Reset(); Clear(); OpenTabs(pi, dirs, land); return S_OK; }
        auto files = (keys & MK_RBUTTON) || !IsDir(dir) ? vector<wstring>() : ShellFiles(d);
        if (to && !files.empty() && (*fx == DROPEFFECT_COPY || *fx == DROPEFFECT_MOVE)) {  // ours to do, so it can be undone
            to->DragLeave();
            Transfer(*fx == DROPEFFECT_MOVE ? Op::Move : Op::Copy, files, dir);
            *fx = DROPEFFECT_NONE;  // the source must not delete anything itself
        } else if (to) to->Drop(d, k, at, fx);
        to.Reset(); data.Reset();
        Clear();
        Refresh();
        return S_OK;
    }
};
