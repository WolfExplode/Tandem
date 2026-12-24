// The details pane: shows what is selected and lets every detail be changed in place. Included by main.cpp.
#pragma once
J Host(const wstring& op, const J& a);
void OpenPalette(const wstring& text = L"");
wstring Alias(const wstring& path);
Quick* QuickFor(const wstring& s);
void SelectOnly(Pane& p, int v);

struct InfoZone { RECT r; wstring tip; std::function<void()> click; std::function<void(POINT)> menu; int star = 0; };
struct Shared { wstring text; int have = 0, can = 0; bool same = true; };
struct InfoPane : DockTab {
    HWND edit = nullptr;
    vector<InfoZone> z;
    int hot = -1, down = -1, scroll = 0, height = 0, grab = -1, gen = 0, stars = 0;
    vector<wstring> want;            // what is selected
    vector<Meta> files;              // what has been read about it
    vector<FILETIME> stamps;
    bool loaded = false, more = false, dropOn = false, busy = false;
    int savingOf = 0;
    bool stale = false;              // the files changed while someone was typing
    wstring key, was, resume;             // the field being typed in, and the one to reopen on the next file
    std::map<wstring, RECT> at;      // where each value is drawn
    vector<wstring> order;           // editable fields from top to bottom
    vector<Change> clip;             // copied details
} I;
DockTab* InfoTab() { return &I; }
std::map<wstring, vector<wstring>> usedValues;  // typed before, offered again
Pool metaPool(1, true);
std::atomic<int> metaBusy{ 0 };
std::shared_ptr<std::atomic<bool>> infoStop = std::make_shared<std::atomic<bool>>(false);

Shared Share(const wstring& key) {
    Shared s;
    bool first = true;
    for (auto& m : I.files) {
        bool can = m.can.count(key) > 0;
        auto i = m.v.find(key);
        wstring t = i == m.v.end() ? L"" : i->second;
        if (!can && t.empty()) continue;
        s.can += can;
        s.have += !t.empty();
        if (first) s.text = t; else if (s.text != t) s.same = false;
        first = false;
    }
    if (!s.same) s.text.clear();
    return s;
}
void InfoRedraw() { if (I.h) InvalidateRect(I.h, nullptr, FALSE); }
void StartInfo(const wstring& key);
void EndInfo(bool commit);
// Reads the details of the selection in the background. "force" rereads the same files.
void InfoSync(bool force) {
    if (!Seen(I) || A().tabs.empty()) return;
    auto want = Selected(A());
    vector<FILETIME> stamps;
    { Tab& t = A().t(); for (int i : t.vis) if (t.items[i].sel) stamps.push_back(t.items[i].mt); }
    bool same = want == I.want;
    if (same && !force && I.loaded && stamps.size() == I.stamps.size() && (stamps.empty() || !memcmp(stamps.data(), I.stamps.data(), stamps.size() * sizeof(FILETIME)))) { InfoRedraw(); return; }
    if (!same) { EndInfo(true); I.scroll = 0; I.loaded = false; I.files.clear(); }
    I.want = want; I.stamps = stamps;
    SyncSections();
    *infoStop = true;
    infoStop = std::make_shared<std::atomic<bool>>(false);
    if (want.empty()) { I.loaded = true; InfoRedraw(); return; }
    factPool.add([want, stop = infoStop] {
        vector<Meta> r;
        for (auto& p : want) { if (*stop) return; r.push_back(ReadMeta(p)); if (r.size() >= 5000) break; }
        PostUI([r = std::move(r), stop]() mutable {
            if (*stop) return;
            if (!I.key.empty()) { I.stale = true; return; }  // don't pull the text away from under someone typing
            I.files = std::move(r);
            I.loaded = true;
            InfoRedraw();
            if (!I.resume.empty()) { wstring k = I.resume; I.resume.clear(); UpdateWindow(I.h); StartInfo(k); }
        });
    });
    InfoRedraw();
}
void DropThumbs(const vector<wstring>& paths) {
    for (auto& p : paths) for (auto i = cache.begin(); i != cache.end();) {
        if (i->first.rfind(p + L"|", 0) != 0 || !i->second.ready) { ++i; continue; }
        if (i->second.t.bmp) { cacheBytes -= (size_t)i->second.t.w * i->second.t.h * 4; DeleteObject(i->second.t.bmp); }
        lru.erase(i->second.it);
        i = cache.erase(i);
    }
}
// Saves in the background, as one step that can be undone.
void SaveEdits(const wstring& label, vector<Edit> edits, std::function<void(const vector<wstring>&)> done, bool undoing) {
    if (edits.empty()) { if (done) done({}); return; }
    metaBusy++;
    I.savingOf = (int)edits.size();
    InfoRedraw();
    metaPool.add([label, edits = std::move(edits), done, undoing, touch = setJ[L"editsChangeDate"].b()] {
        vector<Edit> back;
        vector<wstring> bad, paths;
        for (auto& e : edits) {
            Edit old;
            wstring err = ApplyEdit(e, touch, old);
            if (!old.set.empty()) { std::reverse(old.set.begin(), old.set.end()); back.push_back(std::move(old)); paths.push_back(e.path); }
            if (!err.empty()) bad.push_back(Leaf(e.path) + L": " + err);
        }
        metaBusy--;
        PostUI([=] {
            I.savingOf = 0;
            if (!undoing && !back.empty()) { Step s{ label }; s.edits = back; steps.push_back(std::move(s)); if (steps.size() > 100) steps.erase(steps.begin()); }
            if (!bad.empty()) Toast(edits.size() == 1 ? bad[0] : std::to_wstring(bad.size()) + L" of " + std::to_wstring(edits.size()) + L" not changed. " + bad[0]);
            g_cells.clear();
            DropThumbs(paths);
            for (auto& p : P) p.facts.path = L"?";
            Refresh();
            if (!metaBusy) InfoSync(true);
            SetTimer(wnd, 7, 200, nullptr);
            if (done) done(bad);
        });
    });
}
void UsedValue(const wstring& key, const wstring& text) {
    if (text.empty() || text.size() > 80 || key[0] == L'#' || key == L"track" || key == L"title") return;
    auto& v = usedValues[key];
    std::erase_if(v, [&](const wstring& x) { return SameText(x, text); });
    v.insert(v.begin(), text);
    if (v.size() > 40) v.pop_back();
}
// Gives a field of every selected file the same value. Returns what is wrong with the text, or "".
wstring SetField(const wstring& key, wstring text) {
    text = Trim(text);
    for (auto& c : text) if (c == L'\r' || c == L'\n' || c == L'\t') c = L' ';
    const MetaField* f = FieldFor(key);
    wchar_t type = f ? f->type : key == L"#modified" || key == L"#created" ? L'd' : L'f';
    if (type == L'l' || type == L'g') text = JoinList(SplitList(text));
    if (type == L'n' && !text.empty() && text.find_first_not_of(L"0123456789/") != wstring::npos) return L"\"" + text + L"\" isn't a number";
    vector<Edit> edits;
    for (auto& m : I.files) {
        wstring now = key == L"#modified" ? WhenText(m.modified) : key == L"#created" ? WhenText(m.created) : key == L"#readonly" ? (m.attr & FILE_ATTRIBUTE_READONLY ? L"Yes" : L"") : key == L"#hidden" ? (m.attr & FILE_ATTRIBUTE_HIDDEN ? L"Yes" : L"") : m.v.count(key) ? m.v[key] : L"";
        if (key[0] != L'#' && !m.can.count(key)) continue;
        wstring v = text;
        if (type == L'd') {
            FILETIME t{};
            wstring w = Lower(text), from = now;
            if (w == L"taken") v = m.v[L"taken"];
            else if (w == L"created") v = WhenText(m.created);
            else if (w == L"modified") v = WhenText(m.modified);
            else if (w == L"name") v = FindDate(Leaf(m.path), t) ? WhenText(t) : L"";
            else { wstring e = ParseWhen(text, from, t); if (!e.empty() && !(from.empty() && I.files.size() > 1)) return e; v = e.empty() ? WhenText(t) : L""; }
            if (v.empty() && !(text.empty() && key == L"taken")) { if (I.files.size() == 1) return w == L"name" ? L"There is no date in the name" : L"There is no such date"; continue; }
        }
        if (v == now) continue;
        if (key == L"#readonly" || key == L"#hidden") { DWORD bit = key == L"#hidden" ? FILE_ATTRIBUTE_HIDDEN : FILE_ATTRIBUTE_READONLY; m.attr = v.empty() ? m.attr & ~bit : m.attr | bit; }
        else if (key[0] == L'#') { FILETIME t; if (FindDate(v, t)) (key == L"#modified" ? m.modified : m.created) = t; }
        else if (v.empty()) m.v.erase(key); else m.v[key] = v;
        edits.push_back({ m.path, { { key, v } } });
    }
    UsedValue(key, text);
    wstring title = f ? f->title : key == L"#modified" ? L"Modified" : key == L"#created" ? L"Created" : key == L"#hidden" ? L"Hidden" : L"Read-only";
    if (!edits.empty()) SaveEdits(L"Change " + Lower(title) + L" of " + (edits.size() == 1 ? Leaf(edits[0].path) : Count(edits.size())), edits);
    InfoRedraw();
    return L"";
}
void SetTag(const wstring& tag, bool on) {
    vector<Edit> edits;
    for (auto& m : I.files) {
        if (!m.can.count(L"tags")) continue;
        auto l = SplitList(m.v[L"tags"]);
        size_t n = l.size();
        auto i = std::find_if(l.begin(), l.end(), [&](const wstring& x) { return SameText(x, tag); });
        if (on && i == l.end()) l.push_back(tag); else if (!on && i != l.end()) l.erase(i);
        if (l.size() == n) continue;
        edits.push_back({ m.path, { { L"tags", m.v[L"tags"] = JoinList(l) } } });
    }
    if (on) UsedValue(L"tags", tag);
    if (!edits.empty()) SaveEdits((on ? L"Add tag " : L"Remove tag ") + tag, edits);
    InfoRedraw();
}
void RateSelection(int n) {
    vector<Edit> edits;
    for (auto& p : Selected(A())) edits.push_back({ p, { { L"rating", n ? std::to_wstring(n) : L"" } } });
    if (edits.empty()) return;
    for (auto& m : I.files) if (n) m.v[L"rating"] = std::to_wstring(n); else m.v.erase(L"rating");
    SaveEdits(n ? L"Rate " + Count(edits.size()) : L"Clear the rating of " + Count(edits.size()), edits);
}
void NumberTracks() {
    vector<Edit> edits;
    int n = 0;
    for (auto& m : I.files) if (m.can.count(L"track")) { wstring v = std::to_wstring(++n); if (m.v[L"track"] != v) edits.push_back({ m.path, { { L"track", m.v[L"track"] = v } } }); }
    SaveEdits(L"Number " + std::to_wstring(n) + L" tracks", edits);
    InfoRedraw();
}
void RemovePlace() {
    vector<Edit> e;
    for (auto& m : I.files) if (m.place) { e.push_back({ m.path, { { L"#place" } } }); m.place = false; }
    SaveEdits(L"Remove location from " + Count(e.size()), e);
}
void CopyDetails() {
    I.clip.clear();
    if (I.files.size() != 1) return;
    for (auto& f : kFields) if (auto i = I.files[0].v.find(f.key); i != I.files[0].v.end()) I.clip.push_back({ f.key, i->second });
    if (I.files[0].cover) I.clip.push_back({ L"cover", L"", ReadCover(I.files[0].path) });
    Toast(I.clip.empty() ? L"This file has no details to copy" : L"Copied " + std::to_wstring(I.clip.size()) + L" details. Select other files and choose Paste.");
}
void PasteDetails() {  // titles and track numbers belong to one file, so they only go to one
    vector<Edit> edits;
    for (auto& m : I.files) {
        Edit e{ m.path };
        for (auto& c : I.clip) if (m.can.count(c.key) && !(I.files.size() > 1 && (c.key == L"title" || c.key == L"track"))) e.set.push_back(c);
        for (auto& c : e.set) if (c.key == L"cover") m.cover = true; else m.v[c.key] = c.text;
        if (!e.set.empty()) edits.push_back(e);
    }
    InfoRedraw();
    SaveEdits(L"Paste details to " + Count(edits.size()), edits);
}
void SetCover(const string& bytes) {
    vector<Edit> edits;
    for (auto& m : I.files) if (m.can.count(L"cover") && (!bytes.empty() || m.cover)) { edits.push_back({ m.path, { { L"cover", L"", bytes } } }); m.cover = !bytes.empty(); }
    SaveEdits((bytes.empty() ? L"Remove cover of " : L"Change cover of ") + Count(edits.size()), edits);
    InfoRedraw();
}
void CoverFrom(const wstring& file) { wstring err; string s = CoverBytes(file, err); if (s.empty()) Toast(err.empty() ? L"That picture is empty" : err); else SetCover(s); }
void PickCover() {
    Com<IFileOpenDialog> d; Com<IShellItem> it;
    if (I.files.empty() || FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d)))) return;
    COMDLG_FILTERSPEC f{ L"Pictures", L"*.jpg;*.jpeg;*.png;*.webp;*.bmp;*.gif;*.tif;*.tiff;*.heic;*.avif" };
    d->SetFileTypes(1, &f);
    if (SUCCEEDED(SHCreateItemFromParsingName(Parent(I.files[0].path).c_str(), nullptr, IID_PPV_ARGS(&it)))) d->SetFolder(it.Get());
    it.Reset();
    if (SUCCEEDED(d->Show(wnd)) && SUCCEEDED(d->GetResult(&it))) CoverFrom(OpSink::Path(it.Get()));
}
void PasteCover() {
    if (!OpenClipboard(wnd)) return;
    wstring file;
    HBITMAP b = nullptr;
    if (auto h = (HDROP)GetClipboardData(CF_HDROP)) { file.resize(DragQueryFileW(h, 0, nullptr, 0)); DragQueryFileW(h, 0, file.data(), (UINT)file.size() + 1); }
    else if (HANDLE x = GetClipboardData(CF_BITMAP)) b = (HBITMAP)CopyImage(x, IMAGE_BITMAP, 0, 0, LR_CREATEDIBSECTION);
    CloseClipboard();
    if (b) {
        wchar_t d[MAX_PATH];
        GetTempPathW(MAX_PATH, d);
        wstring t = Join(d, L"tandem-paste-" + std::to_wstring(GetCurrentProcessId()) + L".bmp"), png = t + L".png";
        if (SavePng(b, png)) { J o; if (ConvertImage(png, t + L".jpg", o.set(L"replace", J(true)).set(L"quality", 92)).empty()) CoverFrom(t + L".jpg"); }
        DeleteFileW(png.c_str()); DeleteFileW((t + L".jpg").c_str());
        DeleteObject(b);
    } else if (!file.empty() && IsPicture(Ext(file))) CoverFrom(file);
    else Toast(L"Copy a picture first");
}
void SaveCover() {
    const Meta& m = I.files[0];
    string s = ReadCover(m.path);
    wstring n = Leaf(m.path), base = Join(Parent(m.path), n.substr(0, n.find_last_of(L'.'))), x = PictureType(s) == "image/png" ? L".png" : L".jpg", to = base + x;
    for (int i = 2; Exists(to); i++) to = base + L" " + std::to_wstring(i) + x;
    if (s.empty() || !WriteAll(to, s)) { Toast(L"Couldn't save the cover"); return; }
    Remember(L"Save cover", {}, { to });
    Toast(L"Saved " + Leaf(to));
    Refresh();
}

void FieldMenu(const wstring& key, POINT q) {
    Shared s = Share(key);
    HMENU m = CreatePopupMenu();
    AppendMenuW(m, s.same && !s.text.empty() ? 0 : MF_GRAYED, 1, L"Copy");
    AppendMenuW(m, s.have ? 0 : MF_GRAYED, 2, I.files.size() > 1 ? L"Clear on all" : L"Clear");
    size_t u = s.text.find(L"http");
    wstring link = u == wstring::npos ? L"" : s.text.substr(u, s.text.find_first_of(L" ;\"<>", u) - u);
    if (link.rfind(L"http://", 0) == 0 || link.rfind(L"https://", 0) == 0) AppendMenuW(m, 0, 3, L"Open the link"); else link.clear();
    int c = ShowMenu(m, q, true);
    DestroyMenu(m);
    if (c == 3) OpenOutside(nullptr, link);
    if (c == 1) Host(L"clip.set", J::Array().push(s.text));
    if (c == 2) { wstring e = SetField(key, L""); if (!e.empty()) Toast(e); }
}

// ---------- sections from addons ----------
bool SectionOpen(const Section& x) { return setJ[L"openSections"][x.title.c_str()].b(); }
void AskSection(size_t i) {
    static int next = 0;
    Section& x = sections[i];
    x.token = ++next; x.loading = true; x.error.clear(); x.have.clear();
    J items = SelectedJ(A().t());
    js->Call(x.rows, J::Array().push(items).push(x.token));
}
// Runs once the selection has settled: decides which sections to show, and fills the open ones.
void SyncSections() {
    for (auto& x : sections) x.token = 0;  // answers still on their way are now out of date
    if (sections.empty()) return;
    PostUI([] {
        if (!js || !Seen(I) || A().tabs.empty()) return;
        J items = SelectedJ(A().t());
        for (size_t i = 0; i < sections.size(); i++) {
            bool on = !items.a.empty() && (!sections[i].when || js->Call(sections[i].when, J::Array().push(items)).b());
            if (i >= sections.size()) return;
            sections[i].shown = on;
            sections[i].have.clear(); sections[i].error.clear(); sections[i].loading = false;
            if (on && SectionOpen(sections[i])) AskSection(i);
        }
        InfoRedraw();
    });
}
void ToggleSection(int i) {
    if (i < 0 || i >= (int)sections.size() || !js) return;
    EndInfo(true);
    J o = setJ[L"openSections"];
    if (o.t != J::Obj) o = J::Object();
    bool open = !SectionOpen(sections[i]);
    o.set(sections[i].title.c_str(), J(open));
    setJ.set(L"openSections", o);
    if (open) AskSection(i); else sections[i].token = 0;
    InfoRedraw();
}

void RowMenu(const wstring& name, const wstring& value, POINT q);
void CoverMenu(POINT q);
void NameMenu(const wstring& full, POINT q);
void StarMenu(int now, POINT q);
void TagMenu(const wstring& tag, bool can, bool all, POINT q);
void SectionMenu(int i, POINT q);
void InfoMenu(POINT q);

void SyncDetails() { InfoSync(); SyncSections(); }

// ---------- drawing ----------
int InfoText(HDC dc, const wstring& s, RECT r, HFONT f, COLORREF c, int lines) {  // wraps, and returns the height used
    RECT m{ 0, 0, Width(r), 0 };
    SelectObject(dc, f);
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    DrawTextW(dc, s.c_str(), -1, &m, DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX);
    int h = std::min<int>(m.bottom, tm.tmHeight * lines);
    r.bottom = r.top + h;
    Text(dc, s, r, f, c, DT_WORDBREAK | DT_EDITCONTROL | DT_END_ELLIPSIS);
    return h;
}
void PaintInfo(HDC dc, RECT rc) {
    Fill(dc, rc, C::bar);
    I.z.clear(); I.at.clear(); I.order.clear();
    Pane& p = A();
    Tab& t = p.t();
    int l = S(12), r = rc.right - S(14), y = S(10) - I.scroll, lw = S(82);
    POINT mouse;
    GetCursorPos(&mouse);
    ScreenToClient(I.h, &mouse);
    auto hot = [&](const RECT& q) { return !testMode && I.hot >= 0 && PtInRect(&q, mouse); };
    auto zone = [&](RECT q, const wstring& tip, std::function<void()> f, std::function<void(POINT)> m = nullptr, int star = 0) { I.z.push_back({ q, tip, std::move(f), std::move(m), star }); };
    auto fact = [&](const wstring& a, const wstring& b) {
        if (b.empty()) return;
        Text(dc, a, { l, y, l + lw, y + S(20) }, fSmall, C::dim);
        y += std::max(S(20), InfoText(dc, b, { l + lw, y + S(3), r, 0 }, fSmall, C::text, 3) + S(6));
    };
    auto rule = [&] { y += S(6); Fill(dc, { l, y, r, y + 1 }, C::line); y += S(8); };
    auto link = [&](int& x, const wstring& s, const wstring& tip, std::function<void()> f) {  // small text buttons
        int w = TextW(dc, s, fSmall) + S(14);
        if (x > l && x + w > r) { x = l; y += S(24); }
        RECT q{ x, y, x + w, y + S(22) };
        Round(dc, q, S(4), hot(q) ? C::line : C::hot);
        Text(dc, s, q, fSmall, hot(q) ? C::hotText : C::text, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        zone(q, tip, f);
        x += w + S(5);
    };
    int n = 0, one = -1, nf = 0;  // items, and the files they stand for
    uint64_t total = 0;
    std::map<wstring, int> types;
    for (int v : t.vis) if (t.items[v].sel) { Entry& e = t.items[v]; n++; nf += e.count(); one = v; total += e.isDir() ? 0 : e.size; types[TypeName(e)]++; }
    bool fresh = I.loaded && !I.files.empty() && (int)I.want.size() == nf && n;
    int kinds = 0;
    bool canCover = false, covers = false;
    if (fresh) for (auto& m : I.files) { kinds |= m.kind; canCover |= m.can.count(L"cover") > 0; covers |= m.cover; }

    // what it is
    if (n == 1) {
        Entry& e = t.items[one];
        wstring full = Full(t, e);
        {
            int px = std::min(r - l, S(KindOf(full, e.isDir()) & (M_OTHER | M_FOLDER) ? 96 : 220)) & ~15;
            Thumb* th = px >= 32 ? GetThumb(PictureOf(e, full), e, px) : nullptr;
            int h = th ? th->h : IsPicture(Ext(e.name)) || canCover ? px * 2 / 3 : 0;  // hold the space so nothing jumps
            if (th) DrawBmp(dc, *th, l + (r - l - th->w) / 2, y);
            if (h && canCover) { RECT q{ l, y, r, y + h }; zone(q, L"Click to change the cover, or drop a picture here", [] { PickCover(); }, CoverMenu); if (I.dropOn) Round(dc, q, S(5), CLR_INVALID, C::accent); }
            y += h + (h ? S(10) : 0);
        }
        int top = y;
        y += InfoText(dc, e.shown(), { l, y, r, 0 }, fBold, C::text, 3) + S(3);
        zone({ l, top, r, y }, L"Click to rename", [] { SetFocus(A().list); BeginRename(A()); }, [full](POINT q) { NameMenu(full, q); });
        wstring a = TypeName(e), b;
        if (!e.isDir()) a += L"  \u00B7  " + FmtSize(e.size);
        if (e.set) b = e.set->note;
        else if (p.facts.path == full) for (auto& x : p.facts.lines) if (x.first == L"Dimensions" || x.first == L"Length" || x.first == L"Frame rate" || x.first == L"Bitrate" || x.first == L"Audio" || x.first == L"Pages" || x.first == L"Contains" || (e.isDir() && x.first == L"Size")) b += (b.empty() ? L"" : L"  \u00B7  ") + (x.first == L"Length" && x.second.rfind(L"00:", 0) == 0 ? x.second.substr(3) : x.second);
        y += InfoText(dc, a, { l, y, r, 0 }, fSmall, C::dim, 2) + S(2);
        if (!b.empty()) y += InfoText(dc, b, { l, y, r, 0 }, fSmall, C::dim, 2) + S(2);
    } else if (n > 1) {
        Text(dc, std::to_wstring(n) + L" items selected", { l, y, r, y + S(20) }, fBold, C::text);
        y += S(22);
        vector<std::pair<int, wstring>> k;
        for (auto& x : types) k.push_back({ x.second, x.first });
        std::sort(k.rbegin(), k.rend());
        wstring s = FmtSize(total);
        for (size_t i = 0; i < k.size() && i < 4; i++) s += L"  \u00B7  " + std::to_wstring(k[i].first) + L" " + k[i].second;
        y += InfoText(dc, s, { l, y, r, 0 }, fSmall, C::dim, 3) + S(2);
    } else {
        y += InfoText(dc, Title(t), { l, y, r, 0 }, fBold, C::text, 2) + S(8);
        int nd = 0, nf = 0;
        for (int v : t.vis) { Entry& e = t.items[v]; (e.isDir() ? nd : nf)++; total += e.isDir() ? 0 : e.size; }
        fact(L"Path", t.path);
        fact(L"Folders", std::to_wstring(nd));
        fact(L"Files", std::to_wstring(nf) + L"  (" + FmtSize(total) + L")");
        if (p.disk.total) { fact(L"Drive free", FmtSize(p.disk.free)); fact(L"Drive size", FmtSize(p.disk.total)); }
        Text(dc, L"Select files to see and change their details.", { l, y + S(8), r, y + S(60) }, fSmall, C::dim, DT_WORDBREAK);
        y += S(50);
    }
    if (I.savingOf > 1) { Text(dc, L"Saving " + std::to_wstring(I.savingOf) + L" files\u2026", { l, y, r, y + S(20) }, fSmall, C::accent); y += S(20); }

    // what can be changed
    if (fresh) {
        auto field = [&](const wstring& key, const wstring& title, wstring text, bool same, bool can, const wstring& tip) {
            bool on = I.key == key, wrap = same && !on && key[0] != L'#';
            wstring s = !same ? L"Multiple values" : text;
            RECT m{ 0, 0, r - l - lw - S(8), 0 };
            int h = S(24);
            if (wrap && !s.empty()) { SelectObject(dc, fUi); DrawTextW(dc, s.c_str(), -1, &m, DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX); h = std::clamp<int>(m.bottom + S(8), S(24), S(72)); }
            RECT q{ l + lw - S(6), y, r + S(2), y + h };
            Text(dc, title, { l, y, l + lw - S(8), y + S(24) }, fSmall, C::dim);
            if (on) Round(dc, q, S(4), C::field, C::accent);
            else {
                if (can) Round(dc, q, S(4), hot(q) ? C::hot : Mix(C::bar, C::field, .55));
                RECT x{ q.left + S(6), q.top + (h > S(24) ? S(4) : 0), q.right - S(4), q.bottom - (h > S(24) ? S(3) : 0) };
                Text(dc, s, x, fUi, !same ? C::dim : C::text, h > S(24) ? DT_WORDBREAK | DT_EDITCONTROL | DT_END_ELLIPSIS : DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
            if (can) { I.at[key] = q; I.order.push_back(key); zone(q, tip.empty() ? !same ? L"The files differ. Typing here gives them all the same." : text : tip, [key] { StartInfo(key); }, [key](POINT q) { FieldMenu(key, q); }); }
            y += h + S(3);
        };
        // stars
        Shared rate = Share(L"rating");
        y += S(6);
        if (rate.can) {
            int now = rate.same ? _wtoi(rate.text.c_str()) : 0, lit = I.stars ? I.stars : now;
            for (int i = 1; i <= 5; i++) {
                RECT q{ l + (i - 1) * S(24) - S(2), y, l + i * S(24) - S(2), y + S(24) };
                Text(dc, i <= lit ? L"\uE735" : L"\uE734", q, fTool, i <= lit ? C::accent : C::thumb, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                zone(q, i == now ? L"Click again to clear" : std::to_wstring(i) + (i == 1 ? L" star" : L" stars") + L" (Alt+" + std::to_wstring(i) + L")", [i, now] { RateSelection(i == now ? 0 : i); }, [now](POINT q) { StarMenu(now, q); }, i);
            }
            if (!rate.same) Text(dc, L"Multiple values", { l + S(128), y, r, y + S(24) }, fSmall, C::dim);
            y += S(30);
        }
        // tags
        std::map<wstring, int> count;
        vector<wstring> names;
        int holders = 0;
        for (auto& m : I.files) { if (m.can.count(L"tags")) holders++; auto i = m.v.find(L"tags"); if (i != m.v.end()) for (auto& x : SplitList(i->second)) if (!count[Lower(x)]++) names.push_back(x); }
        if (holders || !names.empty()) {
            int x = l;
            for (auto& g : names) {
                bool all = count[Lower(g)] >= (int)I.files.size();
                int w = std::min(TextW(dc, g, fSmall) + (holders ? S(30) : S(18)), r - l);
                if (x > l && x + w > r) { x = l; y += S(26); }
                RECT q{ x, y, x + w, y + S(22) }, c{ q.right - S(20), q.top, q.right - S(2), q.bottom };
                Round(dc, q, S(11), all ? C::sel : C::bar, all ? CLR_INVALID : C::line);
                Text(dc, g, { q.left + S(9), q.top, holders ? c.left : q.right, q.bottom }, fSmall, all ? C::text : C::dim);
                auto tagMenu = [g, all, can = holders > 0](POINT q) { TagMenu(g, can, all, q); };
                if (!all && holders) zone(q, L"On " + std::to_wstring(count[Lower(g)]) + L" of " + std::to_wstring(I.files.size()) + L". Click to add it to all.", [g] { SetTag(g, true); }, tagMenu);
                else zone(q, g, nullptr, tagMenu);
                if (holders) { Text(dc, L"\uE8BB", c, fTiny, hot(c) ? C::warn : C::dim, DT_CENTER | DT_VCENTER | DT_SINGLELINE); zone(c, L"Remove this tag", [g] { SetTag(g, false); }, tagMenu); }
                x += w + S(5);
            }
            if (holders) {
                bool on = I.key == L"tags";
                int w = on ? S(150) : TextW(dc, L"Add tag", fSmall) + S(32);
                if (x > l && x + w > r) { x = l; y += S(26); }
                RECT q{ x, y, x + std::min(w, r - l), y + S(22) };
                Round(dc, q, S(11), on ? C::field : hot(q) ? C::hot : C::bar, on ? C::accent : C::line);
                if (!on) { Text(dc, L"\uE710", { q.left + S(9), q.top, q.left + S(24), q.bottom }, fTiny, C::accent); Text(dc, L"Add tag", { q.left + S(23), q.top, q.right, q.bottom }, fSmall, C::dim); }
                I.at[L"tags"] = q;
                I.order.push_back(L"tags");
                zone(q, L"Type a tag and press Enter. Keep typing to add more.", [] { StartInfo(L"tags"); });
            }
            y += S(32);
        }
        // fields
        bool rest = false;
        auto each = [&](bool main) {
            for (auto& f : kFields) {
                if (f.type == L's' || f.type == L'g' || !((f.main | f.more) & kinds)) continue;
                Shared s = Share(f.key);
                bool first = (f.main & kinds) || s.have;
                if ((!s.can && !s.have) || first != main) continue;
                if (!main) rest = true;
                if (!main && !I.more) continue;
                wstring shown = s.text;
                if (f.type == L'd' && !shown.empty()) { FILETIME d; if (FindDate(shown, d)) shown = FmtDate(d); }
                field(f.key, f.title, shown, s.same, s.can > 0, f.type == L'd' ? L"A date, or a shift such as +1h 30m or -1y.\nAlso: created, modified, or name (a date in the file name)." : f.type == L'l' ? L"Separate several with ;" : L"");
                if (!wcscmp(f.key, L"track") && s.can > 1) { int x = l + lw - S(6); link(x, L"Number in list order", L"1, 2, 3\u2026 from the top of the list down", [] { NumberTracks(); }); y += S(28); }
            }
        };
        each(true);
        each(false);
        for (auto& m : I.files) if (!m.problem.empty() && m.problem != L" ") { y += InfoText(dc, m.problem, { l, y + S(4), r, 0 }, fSmall, C::warn, 3) + S(8); break; }
        // pictures inside music and video
        int x = l;
        y += S(4);
        if (rest) link(x, I.more ? L"Fewer fields" : L"More fields", L"Show the ones that are empty", [] { I.more = !I.more; InfoRedraw(); });
        if (canCover) {
            link(x, covers ? L"Change cover" : L"Add cover", L"Choose a picture, or drop one on this pane", [] { PickCover(); });
            link(x, L"Paste cover", L"Use the copied picture", [] { PasteCover(); });
            if (covers && n == 1) link(x, L"Save cover", L"Save it as a picture beside this file", [] { SaveCover(); });
            if (covers) link(x, L"Remove cover", L"", [] { SetCover(""); });
        }
        if (n == 1 && !I.files[0].v.empty()) link(x, L"Copy details", L"To paste them onto other files", [] { CopyDetails(); });
        if (!I.clip.empty() && holders) link(x, L"Paste details", n > 1 ? L"Everything copied except title and track" : L"Everything that was copied", [] { PasteDetails(); });
        y += x > l ? S(26) : 0;
        if (n == 1 && !I.files[0].side.empty()) {
            wstring kept;
            for (auto& k : I.files[0].side) if (I.files[0].v.count(k)) kept += (kept.empty() ? L"" : L", ") + k;
            if (!kept.empty()) y += InfoText(dc, L"This type can't hold " + kept + L", so Windows keeps it with the file on this drive. It is lost if the file is zipped, uploaded or put on a FAT or exFAT stick.", { l, y + S(2), r, 0 }, fSmall, C::dim, 5) + S(6);
        }
        rule();
        // the file itself
        bool sameM = true, sameC = true;
        int ro = 0, hid = 0, place = 0;
        for (auto& m : I.files) { sameM &= !CompareFileTime(&m.modified, &I.files[0].modified); sameC &= !CompareFileTime(&m.created, &I.files[0].created); ro += (m.attr & FILE_ATTRIBUTE_READONLY) > 0; hid += (m.attr & FILE_ATTRIBUTE_HIDDEN) > 0; place += m.place; }
        const wchar_t* tip = L"A date, or a shift such as +1h 30m or -1y.\nAlso: taken, created, modified, or name (a date in the file name).";
        field(L"#modified", L"Modified", FmtDate(I.files[0].modified), sameM, true, tip);
        field(L"#created", L"Created", FmtDate(I.files[0].created), sameC, true, tip);
        x = l;
        auto toggle = [&](const wchar_t* key, const wchar_t* title, int on) {
            int w = TextW(dc, title, fSmall) + S(26);
            RECT q{ x, y, x + w, y + S(22) }, c{ x, y + S(4), x + S(14), y + S(18) };
            bool all = on == (int)I.files.size();
            Round(dc, c, S(3), all ? C::accent : C::field, on ? C::accent : hot(q) ? C::text : C::dim);
            if (all) Text(dc, L"\uE73E", c, fTiny, C::bg, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            else if (on) Fill(dc, { c.left + S(4), c.top + S(6), c.right - S(4), c.top + S(8) }, C::accent);
            Text(dc, title, { c.right + S(6), q.top, q.right, q.bottom }, fSmall, C::text);
            zone(q, on && !all ? L"On " + std::to_wstring(on) + L" of " + std::to_wstring(I.files.size()) : L"", [key, all] { SetField(key, all ? L"" : L"Yes"); });
            x += w + S(14);
        };
        y += S(2);
        toggle(L"#readonly", L"Read-only", ro);
        toggle(L"#hidden", L"Hidden", hid);
        y += S(28);
        if (n == 1) {
            const Meta& m = I.files[0];
            if (!t.results.empty() || t.flat != Flat::Off) fact(L"Folder", Parent(m.path));
            for (auto& f : m.facts) fact(f.first, f.second);
            static const std::set<wstring> above{ L"Dimensions", L"Length", L"Frame rate", L"Bitrate", L"Audio", L"Pages", L"Contains", L"Artist", L"Album", L"Title", L"Author", L"Camera", L"Taken" };
            if (p.facts.path == m.path) for (auto& f : p.facts.lines) if (!above.count(f.first) && !(m.dir && f.first == L"Size")) fact(f.first, f.second);
        }
        if (place) {
            wchar_t b[80];
            const Meta* m = nullptr;
            for (auto& q : I.files) if (q.place && !m) m = &q;
            swprintf_s(b, L"%.5f, %.5f", m->lat, m->lon);
            fact(L"Location", place == 1 ? b : std::to_wstring(place) + L" pictures say where they were taken");
            x = l + lw;
            if (place == 1) link(x, L"Map", L"Opens the place on openstreetmap.org", [lat = m->lat, lon = m->lon] { wchar_t u[200]; swprintf_s(u, L"https://www.openstreetmap.org/?mlat=%.6f&mlon=%.6f#map=15/%.6f/%.6f", lat, lon, lat, lon); OpenOutside(nullptr, u); });
            link(x, L"Remove location", L"Before sharing, for example", [] { RemovePlace(); });
            y += S(28);
        }
    }
    // addons
    if (n == 1 && !details.empty()) {
        Entry& e = t.items[one];
        wstring full = Full(t, e);
        static wstring lastPath;
        static vector<wstring> vals;
        if (lastPath != full || vals.size() != details.size()) {
            lastPath = full;
            vals.assign(details.size(), L"");
            PostUI([j = ItemJ(t, e)] { if (js) for (size_t i = 0; i < details.size() && i < vals.size(); i++) vals[i] = js->Call(details[i].cb, J::Array().push(j)).str(); InfoRedraw(); });
        }
        for (size_t i = 0; i < vals.size(); i++) fact(details[i].label, vals[i]);
    }
    if (n) for (size_t k = 0; k < sections.size(); k++) {
        Section& x = sections[k];
        if (!x.shown) continue;
        rule();
        bool open = SectionOpen(x);
        RECT q{ l - S(6), y - S(4), r + S(2), y + S(22) };
        if (hot(q)) Round(dc, q, S(4), C::hot);
        Text(dc, open ? L"\uE70D" : L"\uE76C", { l, q.top, l + S(16), q.bottom }, fTiny, C::accent);
        Text(dc, x.title, { l + S(18), q.top, r, q.bottom }, fUi, C::text);
        zone(q, open ? L"Click to close" : L"Click to open", [k] { ToggleSection((int)k); }, [k](POINT q) { SectionMenu((int)k, q); });
        y = q.bottom + S(4);
        if (!open) continue;
        if (x.loading || !x.error.empty() || x.have.empty()) { y += InfoText(dc, x.loading ? L"Reading\u2026" : !x.error.empty() ? x.error : L"Nothing to show", { l, y, r, 0 }, fSmall, x.error.empty() ? C::dim : C::warn, 4) + S(6); continue; }
        if (x.search) {
            wstring key = L"?" + std::to_wstring(k);
            RECT b{ l, y, r + S(2), y + S(24) };
            Round(dc, b, S(4), C::field, I.key == key ? C::accent : C::line);
            if (I.key != key) Text(dc, x.filter.empty() ? L"Filter" : x.filter, { b.left + S(6), b.top, b.right - S(4), b.bottom }, fUi, x.filter.empty() ? C::dim : C::text);
            I.at[key] = b;
            zone(b, L"", [key] { StartInfo(key); });
            y += S(30);
        }
        wstring f = Lower(Trim(x.filter)), title;
        int seen = 0;
        for (auto& row : x.have) {
            if (row.size() < 2) { title = row.empty() ? L"" : row[0]; continue; }  // a heading, drawn when something under it is
            if (!f.empty() && !Matches(title + L" " + row[0] + L" " + row[1], f)) continue;
            seen++;
            if (!title.empty()) { y += S(4); Text(dc, title, { l, y, r, y + S(20) }, fSmall, C::accent); y += S(20); title.clear(); }
            int top = y;
            Text(dc, row[0], { l, y, l + S(112), y + S(20) }, fSmall, C::dim);
            y += std::max(S(18), InfoText(dc, row[1], { l + S(118), y + S(3), r, 0 }, fSmall, C::text, 4) + S(5));
            zone({ l, top, r, y }, row[0] + L": " + row[1].substr(0, 600), nullptr, [n = row[0], v = row[1]](POINT at) { RowMenu(n, v, at); });
        }
        if (!seen) { Text(dc, L"Nothing matches", { l, y, r, y + S(20) }, fSmall, C::dim); y += S(22); }
    }
    I.height = y + I.scroll + S(10);
    if (I.height > rc.bottom) {
        int len = std::max<int>(S(28), (int)((long long)rc.bottom * rc.bottom / I.height)), at = (int)((long long)(rc.bottom - len) * I.scroll / (I.height - rc.bottom));
        Round(dc, { rc.right - S(8), at + S(2), rc.right - S(3), at + len - S(2) }, S(3), I.grab >= 0 ? C::accent : C::thumb);
    }
    if (I.scroll > std::max<int>(0, I.height - rc.bottom)) { I.scroll = std::max<int>(0, I.height - rc.bottom); PostUI([] { InfoRedraw(); }); }
    if (!I.key.empty()) {  // the text box follows its field
        auto i = I.at.find(I.key);
        if (i != I.at.end()) PostUI([q = i->second] { if (I.key.empty()) return; RECT w; GetWindowRect(I.edit, &w); MapWindowPoints(nullptr, I.h, (POINT*)&w, 2); int hh = S(17), px = I.key == L"tags" ? S(10) : S(6); RECT to{ q.left + px, q.top + (Height(q) - hh) / 2, q.right - px + S(2), 0 }; to.bottom = to.top + hh; if (!EqualRect(&w, &to)) SetWindowPos(I.edit, HWND_TOP, to.left, to.top, Width(to), hh, SWP_NOACTIVATE | SWP_SHOWWINDOW); });
    }
}

// ---------- typing ----------
struct Offers : IEnumString {  // earlier values, for the drop-down under the text box
    LONG n = 1;
    vector<wstring> v;
    size_t at = 0;
    virtual ~Offers() {}
    STDMETHODIMP QueryInterface(REFIID r, void** o) override { if (r == IID_IUnknown || r == IID_IEnumString) { *o = this; AddRef(); return S_OK; } *o = nullptr; return E_NOINTERFACE; }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&n); }
    STDMETHODIMP_(ULONG) Release() override { LONG c = InterlockedDecrement(&n); if (!c) delete this; return c; }
    STDMETHODIMP Next(ULONG c, LPOLESTR* s, ULONG* got) override { ULONG i = 0; for (; i < c && at < v.size(); i++) if (FAILED(SHStrDupW(v[at++].c_str(), &s[i]))) break; if (got) *got = i; return i == c ? S_OK : S_FALSE; }
    STDMETHODIMP Skip(ULONG c) override { at += c; return S_OK; }
    STDMETHODIMP Reset() override { at = 0; return S_OK; }
    STDMETHODIMP Clone(IEnumString**) override { return E_NOTIMPL; }
};
Offers* offers = nullptr;
Com<IAutoComplete2> offerBox;
void StartInfo(const wstring& key) {
    if (!I.h || !I.loaded) return;
    if (I.key != key) EndInfo(true);
    auto at = I.at.find(key);
    if (at == I.at.end()) return;
    Shared s = Share(key);
    if (key == L"#modified" || key == L"#created") {
        s.same = true;
        for (auto& m : I.files) if (CompareFileTime(key == L"#created" ? &m.created : &m.modified, key == L"#created" ? &I.files[0].created : &I.files[0].modified)) s.same = false;
        s.text = s.same ? WhenText(key == L"#created" ? I.files[0].created : I.files[0].modified) : L"";
    }
    offers->v = usedValues[key];  // earlier values, then ones from the files at hand
    for (auto& m : I.files) if (auto i = m.v.find(key); i != m.v.end() && offers->v.size() < 80) if (std::find(offers->v.begin(), offers->v.end(), i->second) == offers->v.end()) offers->v.push_back(i->second);
    if (key == L"genre") for (auto g : kGenres) if (std::find(offers->v.begin(), offers->v.end(), g) == offers->v.end()) offers->v.push_back(g);
    Com<IAutoCompleteDropDown> dd;
    if (offerBox && SUCCEEDED(offerBox.As(&dd))) dd->ResetEnumerator();
    if (offerBox) offerBox->Enable(key[0] != L'#' && key[0] != L'?' && key != L"title" && key != L"track" && key != L"taken");
    I.busy = true;
    I.key = key;
    bool filter = key[0] == L'?';
    I.was = key == L"tags" ? L"" : filter ? sections[_wtoi(key.c_str() + 1)].filter : s.text;
    SetWindowTextW(I.edit, I.was.c_str());
    SendMessageW(I.edit, EM_SETCUEBANNER, TRUE, (LPARAM)(filter ? L"Filter" : s.same ? L"" : L"Multiple values"));
    // keep it in view
    RECT c, q = at->second;
    GetClientRect(I.h, &c);
    if (q.top < 0) I.scroll = std::max(0, I.scroll + (int)q.top - S(10)); else if (q.bottom > c.bottom) I.scroll += q.bottom - c.bottom + S(10);
    InfoRedraw();
    SetWindowPos(I.edit, HWND_TOP, q.left + S(6), q.top + S(3), Width(q) - S(10), S(17), SWP_SHOWWINDOW);
    SetFocus(I.edit);
    SendMessageW(I.edit, EM_SETSEL, 0, -1);
    I.busy = false;
}
void EndInfo(bool commit) {
    if (I.key.empty() || I.busy) return;
    I.busy = true;
    wstring key = I.key, text = Trim(WinText(I.edit));
    I.key.clear();
    ShowWindow(I.edit, SW_HIDE);
    if (GetFocus() == I.edit) SetFocus(A().list);
    I.busy = false;
    if (key[0] == L'?') { int k = _wtoi(key.c_str() + 1); if (!commit && k < (int)sections.size()) sections[k].filter.clear(); }  // Esc clears the filter
    else if (commit && text != I.was) {
        if (key == L"tags") { for (auto& x : SplitList(text)) SetTag(x, true); }
        else { wstring e = SetField(key, text); if (!e.empty()) Toast(e); }
    }
    if (I.stale) { I.stale = false; InfoSync(true); }
    InfoRedraw();
}
LRESULT CALLBACK InfoEdit(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_GETDLGCODE) return DLGC_WANTALLKEYS;
    if (m == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE || w == VK_TAB)) return 0;
    bool tag = I.key == L"tags";
    if (m == WM_CHAR && tag && (w == L',' || w == L';')) { m = WM_KEYDOWN; w = VK_RETURN; }
    if (m == WM_KEYDOWN) {
        wstring key = I.key;
        if (w == VK_ESCAPE) { EndInfo(false); return 0; }
        if (w == VK_BACK && tag && !GetWindowTextLengthW(h)) { auto s = Share(L"tags"); auto l = SplitList(s.text); if (s.same && !l.empty()) SetTag(l.back(), false); return 0; }
        if (w == VK_RETURN) {
            bool again = tag && !Trim(WinText(h)).empty();
            EndInfo(true);
            if (again) { UpdateWindow(I.h); StartInfo(L"tags"); }
            return 0;
        }
        if (w == VK_TAB) {
            auto o = I.order;
            int i = (int)(std::find(o.begin(), o.end(), key) - o.begin()) + (GetKeyState(VK_SHIFT) < 0 ? -1 : 1);
            EndInfo(true);
            UpdateWindow(I.h);
            if (i >= 0 && i < (int)o.size()) StartInfo(o[i]);
            return 0;
        }
        if ((w == VK_DOWN || w == VK_UP) && GetKeyState(VK_CONTROL) < 0) {  // the same field on the next file
            Pane& p = A();
            int to = p.t().focus + (w == VK_UP ? -1 : 1);
            if (to < 0 || to >= (int)p.t().vis.size()) return 0;
            EndInfo(true);
            I.resume = key;
            SelectOnly(p, to);
            InfoSync();
            return 0;
        }
    }
    if (m == WM_KILLFOCUS && !I.busy) { auto r = DefSubclassProc(h, m, w, l); EndInfo(true); return r; }
    return DefSubclassProc(h, m, w, l);
}
struct InfoDrop : IDropTarget {
    LONG n = 1;
    wstring file;
    virtual ~InfoDrop() {}
    STDMETHODIMP QueryInterface(REFIID r, void** o) override { if (r == IID_IUnknown || r == IID_IDropTarget) { *o = this; AddRef(); return S_OK; } *o = nullptr; return E_NOINTERFACE; }
    STDMETHODIMP_(ULONG) AddRef() override { return InterlockedIncrement(&n); }
    STDMETHODIMP_(ULONG) Release() override { LONG c = InterlockedDecrement(&n); if (!c) delete this; return c; }
    void Mark(bool on) { I.dropOn = on; InfoRedraw(); }
    STDMETHODIMP DragEnter(IDataObject* d, DWORD, POINTL, DWORD* fx) override {
        FORMATETC f{ CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
        STGMEDIUM m{};
        file.clear();
        if (SUCCEEDED(d->GetData(&f, &m))) { auto h = (HDROP)m.hGlobal; if (DragQueryFileW(h, ~0u, nullptr, 0) == 1) { file.resize(DragQueryFileW(h, 0, nullptr, 0)); DragQueryFileW(h, 0, file.data(), (UINT)file.size() + 1); } ReleaseStgMedium(&m); }
        bool can = false;
        for (auto& x : I.files) can |= x.can.count(L"cover") > 0;
        if (!can || !IsPicture(Ext(file))) file.clear();
        *fx = file.empty() ? DROPEFFECT_NONE : DROPEFFECT_COPY;
        Mark(!file.empty());
        return S_OK;
    }
    STDMETHODIMP DragOver(DWORD, POINTL, DWORD* fx) override { *fx = file.empty() ? DROPEFFECT_NONE : DROPEFFECT_COPY; return S_OK; }
    STDMETHODIMP DragLeave() override { Mark(false); return S_OK; }
    STDMETHODIMP Drop(IDataObject*, DWORD, POINTL, DWORD* fx) override { Mark(false); *fx = file.empty() ? DROPEFFECT_NONE : DROPEFFECT_COPY; if (!file.empty()) CoverFrom(file); return S_OK; }
};
LRESULT CALLBACK InfoProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    POINT q{ GET_X_LPARAM(l), GET_Y_LPARAM(l) };
    auto at = [&](POINT p) { for (int i = (int)I.z.size() - 1; i >= 0; i--) if (PtInRect(&I.z[i].r, p)) return i; return -1; };
    RECT c;
    GetClientRect(h, &c);
    auto scroll = [&](int to) { to = std::clamp(to, 0, std::max(0, I.height - (int)c.bottom)); if (to != I.scroll) { I.scroll = to; InfoRedraw(); } };
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); if (!A().tabs.empty()) Buffered(h, dc, PaintInfo); EndPaint(h, &ps); return 0; }
    case WM_MOUSEWHEEL: scroll(I.scroll - GET_WHEEL_DELTA_WPARAM(w) * S(60) / 120); return 0;
    case WM_COMMAND: if (HIWORD(w) == EN_CHANGE && !I.busy && !I.key.empty() && I.key[0] == L'?') { size_t k = (size_t)_wtoi(I.key.c_str() + 1); if (k < sections.size()) { sections[k].filter = WinText(I.edit); InfoRedraw(); } } return 0;
    case WM_CTLCOLOREDIT: SetTextColor((HDC)w, C::text); SetBkColor((HDC)w, C::field); SetDCBrushColor((HDC)w, C::field); return (LRESULT)GetStockObject(DC_BRUSH);
    case WM_LBUTTONDOWN: {
        if (q.x > c.right - S(12) && I.height > c.bottom) { I.grab = q.y; SetCapture(h); return 0; }
        I.down = at(q);
        wstring was = I.key;
        if (!was.empty()) { EndInfo(true); UpdateWindow(h); I.down = at(q); }
        SetCapture(h);
        return 0;
    }
    case WM_LBUTTONUP: {
        if (GetCapture() == h) ReleaseCapture();
        if (I.grab >= 0) { I.grab = -1; InfoRedraw(); return 0; }
        int z = at(q);
        if (z >= 0 && z == I.down && I.z[z].click) { auto f = I.z[z].click; f(); }
        I.down = -1;
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (I.grab >= 0) { int by = q.y - I.grab; I.grab = q.y; scroll(I.scroll + MulDiv(by, I.height, std::max<int>(1, c.bottom))); return 0; }
        int z = at(q), stars = z >= 0 ? I.z[z].star : 0;
        if (z != I.hot || stars != I.stars) {
            I.hot = z; I.stars = stars;
            SendMessageW(tipWnd, TTM_POP, 0, 0);
            TTTOOLINFOW ti{ sizeof ti, 0, h, 2 };
            ti.lpszText = z >= 0 ? (LPWSTR)I.z[z].tip.c_str() : (LPWSTR)L"";
            SendMessageW(tipWnd, TTM_UPDATETIPTEXTW, 0, (LPARAM)&ti);
            InfoRedraw();
            TRACKMOUSEEVENT te{ sizeof te, TME_LEAVE, h, 0 };
            TrackMouseEvent(&te);
        }
        return 0;
    }
    case WM_RBUTTONUP: { int z = at(q); ClientToScreen(h, &q); if (z >= 0 && I.z[z].menu) { auto f = I.z[z].menu; f(q); } else InfoMenu(q); return 0; }
    case WM_MOUSELEAVE: I.hot = -1; I.stars = 0; InfoRedraw(); return 0;
    case WM_SETCURSOR: { POINT p; GetCursorPos(&p); ScreenToClient(h, &p); int z = at(p); if ((HWND)w == h && z >= 0 && I.z[z].click) { SetCursor(LoadCursor(nullptr, IDC_HAND)); return TRUE; } break; }
    }
    return DefWindowProcW(h, m, w, l);
}
void MakeInfo() {
    WNDCLASSEXW wc{ sizeof wc, CS_HREDRAW | CS_VREDRAW, InfoProc, 0, 0, hInst, nullptr, LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"TandemInfo" };
    RegisterClassExW(&wc);
    I.h = CreateWindowExW(0, L"TandemInfo", L"", WS_CHILD | WS_CLIPCHILDREN, 0, 0, 10, 10, wnd, nullptr, hInst, nullptr);
    I.edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, I.h, nullptr, hInst, nullptr);
    offers = new Offers;
    if (SUCCEEDED(CoCreateInstance(CLSID_AutoComplete, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&offerBox)))) { offerBox->Init(I.edit, offers, nullptr, nullptr); offerBox->SetOptions(ACO_AUTOSUGGEST | ACO_UPDOWNKEYDROPSLIST); }
    SetWindowSubclass(I.edit, InfoEdit, 1, 0);
    auto* d = new InfoDrop;
    RegisterDragDrop(I.h, d);
    d->Release();
    TTTOOLINFOW ti{ sizeof ti, TTF_SUBCLASS, I.h, 2, { 0, 0, 20000, 20000 } };
    ti.lpszText = (LPWSTR)L"";
    SendMessageW(tipWnd, TTM_ADDTOOLW, 0, (LPARAM)&ti);
}
// First field, for Ctrl+E.
void EditDetails() {
    if (!Seen(I)) Do(L"detail");
    I.resume = L"";
    if (I.loaded && I.want == Selected(A()) && !I.want.empty()) { UpdateWindow(I.h); for (auto& k : I.order) if (k != L"tags") { StartInfo(k); return; } }
    for (auto& f : kFields) if (f.main & (KindOf(Selected(A()).empty() ? L"" : Selected(A())[0], false))) { I.resume = f.key; break; }
    InfoSync(true);
}

// ---------- the palette ----------
// One box (Ctrl+K) that finds any command, addon tool, open tab or folder by a few letters of its name.
void PickOne(int pi, int k);
struct PalItem { wstring title, hint; wchar_t glyph; std::function<void()> run; int score = 0; CodeAt at; wstring script; };  // at, script: what made it, for Edit
struct Palette { HWND h = nullptr, edit = nullptr; vector<PalItem> all, show; int at = 0, top = 0; } pal;
constexpr int PAL_ROWS = 11;
// Every letter must appear in order; starts of words and unbroken runs count for more.
int Fuzzy(const wstring& text, const wstring& what) {
    if (what.empty()) return 1;
    wstring t = Lower(text), f;
    for (wchar_t c : Lower(what)) if (c != L' ') f += c;
    size_t whole = t.find(Lower(what));
    if (whole != wstring::npos) return 1000 - (int)std::min<size_t>(whole, 200) + (whole == 0 || !iswalnum(t[whole - 1]) ? 500 : 0) - (int)std::min<size_t>(t.size(), 200) / 4;
    int score = 0, run = 0;
    size_t p = 0;
    for (wchar_t c : f) {
        size_t start = wstring::npos, next = t.find(c, p);
        if (next == wstring::npos) return 0;
        if (next != p || !run) for (size_t i = next; i != wstring::npos; i = t.find(c, i + 1)) if (!i || !iswalnum(t[i - 1])) { start = i; break; }
        if (start != wstring::npos) next = start;
        run = next == p && p ? run + 1 : 0;
        score += 10 + run * 8 + (!next || !iswalnum(t[next - 1]) ? 25 : 0);
        p = next + 1;
    }
    return score > (int)f.size() * 18 ? score : 0;  // letters scattered about are not a match
}
bool LooksLikePath(const wstring& s) { return !s.empty() && (s[0] == L'/' || s[0] == L'%' || (s.size() > 1 && s[1] == L':') || s.rfind(L"\\\\", 0) == 0); }
void PalFill() {
    pal.all.clear();
    for (auto& a : kActs) if (wcscmp(a.act, L"palette")) pal.all.push_back({ a.title, a.key, a.glyph ? a.glyph : a.pic == 2 ? L'\uE8B7' : a.pic ? L'\uE8FD' : L'\uE89F', [n = wstring(a.act)] { Do(n); } });
    for (auto& c : commands) { size_t t = c.title.find(L'\t'); pal.all.push_back({ c.title.substr(0, t), t == wstring::npos ? c.group : c.title.substr(t + 1), 0xEA86, [cb = c.cb] { if (js) js->Call(cb, J::Array()); }, 0, c.at, c.script }); }
    std::set<wstring> seen;
    for (int i = 0; i < DOCKS; i++) if (i > MID2 || DockUp(i)) for (int k = 0; k < (int)P[i].tabs.size(); k++) { Tab& t = *P[i].tabs[k]; if (i == act && k == P[i].cur) continue; pal.all.push_back({ Title(t), t.isApp() ? L"Tab" : L"Tab: " + t.path, 0xE7C3, [i, k] { if (k < (int)P[i].tabs.size()) { OpenDock(i); PickOne(i, k); } } }); }
    auto place = [&](const wstring& name, const wstring& path) { if (!path.empty() && seen.insert(Lower(path)).second) pal.all.push_back({ name, path, 0xE838, [path] { Go(A(), path); } }); };
    for (auto& a : setJ[L"aliases"].o) place(a.first, a.second.str());
    for (auto n : { L"Desktop", L"Documents", L"Downloads", L"Pictures", L"Videos", L"Music", L"Home" }) place(n, Alias(L"/" + wstring(n)));
    for (auto& r : visited) place(Leaf(r.path), r.path);
}
void PalSearch() {
    wstring s = Trim(WinText(pal.edit));
    pal.show.clear();
    pal.at = pal.top = 0;
    if (Quick* q = QuickFor(s)) {
        wstring x = Trim(s.substr(1));
        pal.show.push_back({ q->title + (x.empty() ? L"" : L": " + x), L"Enter", 0xE756, [run = q->run, x] { if (js && !x.empty()) js->Call(run, J::Array().push(x)); } });
        for (auto& o : q->past) if (o != x && (x.empty() || Fuzzy(o, x))) pal.show.push_back({ o, L"Earlier", 0xE81C, [run = q->run, o] { if (js) js->Call(run, J::Array().push(o)); } });
        if (!x.empty()) pal.show[0].hint = L"Enter";
    } else if (LooksLikePath(s)) pal.show.push_back({ L"Go to " + s, L"Folder", 0xE838, [s] { Go(A(), s); } });
    else {
        for (auto& i : pal.all) if (int k = std::max(Fuzzy(i.title, s), Fuzzy(i.hint, s) / 3)) { pal.show.push_back(i); pal.show.back().score = k; }
        std::stable_sort(pal.show.begin(), pal.show.end(), [](auto& a, auto& b) { return a.score > b.score; });
        if (s.empty()) for (auto& q : quicks) pal.show.insert(pal.show.begin(), PalItem{ q.title, wstring(L"Type ") + q.key, 0xE756, [k = q.key] { PostUI([k] { OpenPalette(wstring(1, k)); }); } });
    }
    InvalidateRect(pal.h, nullptr, FALSE);
}
void PaintPal(HDC dc, RECT rc) {
    Fill(dc, rc, C::bar);
    Frame(dc, rc, C::line);
    Fill(dc, { 1, 1, rc.right - 1, S(44) }, C::field);
    Text(dc, L"\uE721", { S(14), 0, S(36), S(44) }, fGlyph, C::accent);
    Fill(dc, { 0, S(44), rc.right, S(44) + 1 }, C::line);
    for (int i = 0; i < PAL_ROWS && pal.top + i < (int)pal.show.size(); i++) {
        auto& x = pal.show[pal.top + i];
        RECT q{ S(6), S(50) + i * S(30), rc.right - S(6), S(80) + i * S(30) };
        if (pal.top + i == pal.at) Round(dc, q, S(4), C::sel);
        Text(dc, wstring(1, x.glyph), { q.left + S(8), q.top, q.left + S(30), q.bottom }, fGlyph, C::accent);
        int w = std::min(TextW(dc, x.title, fUi) + S(6), Width(q) - S(40));
        Text(dc, x.title, { q.left + S(34), q.top, q.left + S(34) + w, q.bottom }, fUi, C::text);
        if (q.right - q.left - S(60) - w > S(30)) Text(dc, x.hint, { q.left + S(50) + w, q.top, q.right - S(10), q.bottom }, fSmall, C::dim, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS);
    }
    if (pal.show.empty()) Text(dc, L"Nothing matches", { S(20), S(50), rc.right, S(80) }, fUi, C::dim);
}
void ClosePalette() { if (!pal.h) return; HWND h = pal.h; pal.h = nullptr; DestroyWindow(h); }
void PalRun(int i) {
    if (i < 0 || i >= (int)pal.show.size()) return;
    wstring s = Trim(WinText(pal.edit));
    if (Quick* q = QuickFor(s)) if (wstring x = Trim(s.substr(1)); !x.empty()) { std::erase(q->past, x); q->past.insert(q->past.begin(), x); }
    auto f = pal.show[i].run;
    ClosePalette();
    SetFocus(A().list);
    f();
}
void PalEditItem(int i) {  // Ctrl+Enter
    if (i < 0 || i >= (int)pal.show.size() || !Exists(pal.show[i].at.file)) return;
    CodeAt at = pal.show[i].at;
    ClosePalette();
    EditAt(at);
}
void PalMenu(int i, POINT q) {
    if (i < 0 || i >= (int)pal.show.size() || !Exists(pal.show[i].at.file)) return;
    Menu k;
    k.add(L"Run", [i] { PalRun(i); });
    EditEntries(k, pal.show[i].at, pal.show[i].script);
    k.show(q);
}
LRESULT CALLBACK PalEdit(HWND h, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR) {
    if (m == WM_CHAR && (w == VK_RETURN || w == VK_ESCAPE || w == VK_TAB || w == 11)) return 0;
    if (m == WM_KEYDOWN) {
        int n = (int)pal.show.size(), to = -1;
        if (w == VK_ESCAPE || (w == 'K' && GetKeyState(VK_CONTROL) < 0)) { ClosePalette(); SetFocus(A().list); return 0; }
        if (w == VK_RETURN) { if (GetKeyState(VK_CONTROL) < 0) PalEditItem(pal.at); else PalRun(pal.at); return 0; }
        if (w == VK_DOWN) to = pal.at + 1; if (w == VK_UP) to = pal.at + n - 1; if (w == VK_NEXT) to = std::min(n - 1, pal.at + PAL_ROWS); if (w == VK_PRIOR) to = std::max(0, pal.at - PAL_ROWS);
        if (to >= 0 && n) { pal.at = to % n; pal.top = std::clamp(pal.top, std::max(0, pal.at - PAL_ROWS + 1), pal.at); InvalidateRect(pal.h, nullptr, FALSE); return 0; }
    }
    return DefSubclassProc(h, m, w, l);
}
LRESULT CALLBACK PalProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    int row = pal.top + (GET_Y_LPARAM(l) - S(50)) / S(30);
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); Buffered(h, dc, PaintPal); EndPaint(h, &ps); return 0; }
    case WM_CTLCOLOREDIT: SetTextColor((HDC)w, C::text); SetBkColor((HDC)w, C::field); SetDCBrushColor((HDC)w, C::field); return (LRESULT)GetStockObject(DC_BRUSH);
    case WM_COMMAND: if (HIWORD(w) == EN_CHANGE) PalSearch(); return 0;
    case WM_ACTIVATE: if (LOWORD(w) == WA_INACTIVE && !testMode) PostUI([] { ClosePalette(); }); return 0;
    case WM_MOUSEMOVE: if (GET_Y_LPARAM(l) > S(50) && row < (int)pal.show.size() && row != pal.at) { pal.at = row; InvalidateRect(h, nullptr, FALSE); } return 0;
    case WM_LBUTTONUP: if (GET_Y_LPARAM(l) > S(50)) PalRun(row); return 0;
    case WM_RBUTTONUP: if (GET_Y_LPARAM(l) > S(50)) { POINT q{ GET_X_LPARAM(l), GET_Y_LPARAM(l) }; ClientToScreen(h, &q); PalMenu(row, q); } return 0;
    case WM_MOUSEWHEEL: pal.top = std::clamp(pal.top - GET_WHEEL_DELTA_WPARAM(w) / 40, 0, std::max(0, (int)pal.show.size() - PAL_ROWS)); InvalidateRect(h, nullptr, FALSE); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
void OpenPalette(const wstring& text) {
    EndEdit(true);
    EndInfo(true);
    ClosePalette();
    static bool made = false;
    if (!made) { WNDCLASSEXW wc{ sizeof wc, CS_DROPSHADOW, PalProc, 0, 0, hInst, nullptr, LoadCursor(nullptr, IDC_ARROW), nullptr, nullptr, L"TandemPalette" }; RegisterClassExW(&wc); made = true; }
    PalFill();
    RECT o;
    GetWindowRect(wnd, &o);
    int w = std::min(S(620), Width(o) - S(40)), hh = S(56) + PAL_ROWS * S(30);
    pal.h = CreateWindowExW(WS_EX_TOOLWINDOW, L"TandemPalette", L"", WS_POPUP | WS_CLIPCHILDREN, (o.left + o.right - w) / 2, o.top + S(90), w, hh, wnd, nullptr, hInst, nullptr);
    pal.edit = CreateWindowExW(0, L"EDIT", text.c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, S(38), S(13), w - S(50), S(20), pal.h, (HMENU)1, hInst, nullptr);
    SendMessageW(pal.edit, WM_SETFONT, (WPARAM)fUi, 0);
    SendMessageW(pal.edit, EM_SETCUEBANNER, TRUE, (LPARAM)L"Find a command, tab or folder, or type a path");
    SetWindowSubclass(pal.edit, PalEdit, 1, 0);
    PalSearch();
    if (testMode) return;
    ShowWindow(pal.h, SW_SHOW);
    SetFocus(pal.edit);
    SendMessageW(pal.edit, EM_SETSEL, text.size(), text.size());
}
