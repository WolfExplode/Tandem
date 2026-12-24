// Hosts addons on the JavaScript engine that ships with Windows (Chakra, ES2017).
// One bridge function carries everything: native(op, jsonArgs) -> json.
#pragma once
#include "util.h"
#define USE_EDGEMODE_JSRT
#include <jsrt.h>

inline const wchar_t* kPrelude = LR"JS(
(function (g) {
  var shares = {}, cbs = {}, next = 1 + Math.floor(Math.random() * 2000) * 1000000;  // a late reply to addons from before a reload finds nothing here
  function reg(f) { if (typeof f !== 'function') return 0; cbs[next] = f; return next++; }
  g.__call = function (id, json) {
    var f = cbs[id]; if (!f) return 'null';
    var r = f.apply(null, JSON.parse(json));
    if (r && typeof r.then === 'function') { r.then(null, function (e) { report(e); }); return 'null'; }
    return r === undefined ? 'null' : JSON.stringify(r);
  };
  function report(e) { native('error', String(e && e.stack || e)); }
  function native(op) {
    var r = JSON.parse(__native(op, JSON.stringify([].slice.call(arguments, 1))) || 'null');
    if (r && r.__error) throw new Error(r.__error);
    return r;
  }
  function later(op) {
    var a = [].slice.call(arguments);
    return new Promise(function (ok, no) {
      a.splice(1, 0, reg(function (v, err) { err ? no(new Error(err)) : ok(v); }));
      native.apply(null, a);
    });
  }
  // The line of the addon that asked for something. Of several, the outermost: where its own helper was called, not the helper.
  function line(id) {
    var at = 0, k = '(' + id + '.js:';
    try { throw new Error(); } catch (e) {
      String(e.stack).split('\n').forEach(function (l) { var i = l.lastIndexOf(k); if (i >= 0 && l.indexOf('at Global code') < 0) at = parseInt(l.slice(i + k.length), 10) || at; });
    }
    return at;
  }
  function pane(which) {
    return {
      get path() { return native('pane.path', which); },
      get shown() { return native('pane.shown', which); },
      get selected() { return native('pane.items', which, true); },
      get items() { return native('pane.items', which, false); },
      get tiles() { return native('pane.items', which, 2); },
      get title() { return native('pane.title', which); },
      get list() { return native('pane.list', which); },
      get focused() { return native('pane.focused', which); },
      get paths() { return this.selected.map(function (i) { return i.path; }); },
      go: function (p, o) { return native('pane.go', which, p, !!(o && o.newTab)); },
      select: function (names) { native('pane.select', which, [].concat(names)); },
      show: function (title, paths, groups, o) { native('pane.show', which, title, [].concat(paths), groups || [], !!(o && o.keep)); },
      refresh: function () { native('pane.refresh', which); },
      set filter(t) { native('pane.filter', which, String(t)); },
      set view(v) { native('pane.view', which, v); },
      get tabs() { return native('pane.tabs', which); }, set tabs(t) { native('pane.settabs', which, t); },
      tab: function (i) { native('pane.tab', which, i); }
    };
  }
  g.__make = function (id) {
    function job() { return later.apply(null, [].slice.call(arguments).concat([id])); }  // closing one of this addon's panels stops it
    var app = {
      name: id,
      share: function (what, f) { shares[what] = f; },
      shared: function (what) { return shares[what]; },
      pane: pane(0), other: pane(1),
      button: function (o) { native('reg.button', id, o.label || '', o.icon || '', o.tip || '', reg(o.run), reg(o.ctrl), line(id), o.source || ''); },
      command: function (o) { native('reg.command', id, o.title, o.key || '', reg(o.run), o.group || '', line(id), o.source || ''); },
      menu: function (o) {  // a label that is worked out decides by itself whether the entry is offered
        var named = typeof o.label === 'function';
        native('reg.menu', id, named ? '' : o.label, reg(named ? function (items) { return (!o.when || o.when(items)) && String(o.label(items) || ''); } : o.when), reg(o.run), o.group || '');
      },
      quick: function (o) { native('reg.quick', id, o.key, o.title || '', reg(o.run)); },
      search: function (o) {
        native('reg.search', id, o.hint || 'Search in {folder}', reg(o.run), reg(o.menu));
        return { set hint(t) { native('search.hint', String(t)); } };
      },
      status: function (f, o) { native('reg.status', id, reg(f), reg(o && o.click)); },
      refreshStatus: function () { native('status.now'); },
      marks: function (m) { native('marks', id, m || {}); },
      watch: function (paths, f) { native('watch', id, [].concat(paths || []), reg(f)); },
      get showing() { return native('showing'); },
      exec: function (args, o) { return later('exec', [].concat(args).map(String), o || {}); },
      section: function (o) {
        var c = native('reg.section', id, o.title, reg(o.when), reg(function (items, token) {
          new Promise(function (ok) { ok(o.rows(items)); }).then(function (r) {
            native('section.rows', c, token, (r || []).map(function (x) { return typeof x === 'string' ? [x] : Array.isArray(x) ? [String(x[0]), String(x[1])] : [String(x.label), String(x.value)]; }), '');
          }, function (e) { native('section.rows', c, token, [], String(e && e.message || e)); });
        }), !!o.search);
      },
      detail: function (o) { native('reg.detail', id, o.label, reg(o.value)); },
      on: function (ev, f) { native('reg.on', id, ev, reg(f)); },
      column: function (o) {
        var c = native('reg.column', id, o.title, o.width || 90, o.align === 'right', reg(function (items) {
          items.forEach(function (it) {
            var v; try { v = o.value(it); } catch (e) { report(e); return; }
            if (v && typeof v.then === 'function') v.then(function (t) { put(it, t); }, report); else put(it, v);
          });
        }));
        function put(it, t) { var n = null; if (t && typeof t === 'object') { n = t.sort; t = t.text; } else if (typeof t === 'number') n = t; native('cell', c, it.path, it.key, t === undefined || t === null ? '' : String(t), n); }
      },
      run: function (args, o) { o = o || {}; return later('run', [].concat(args).map(String), o.cwd || '', o.title || '', o.show || 'console', reg(o.heard)); },
      open: function (p, o) { native('open', p, o || {}); },
)JS" LR"JS(      panel: function (o) {
        var no, p = {
          get values() { return native('panel.values', no) || {}; },
          set: function (k, v) { native('panel.set', no, k, v); },
          preview: function (t) { native('panel.preview', no, [].concat(t).join('\n')); },
          status: function (t) { native('panel.status', no, String(t)); },
          show: function (keys, on) { native('panel.show', no, [].concat(keys), on !== false); },
          button: function (i, o) { native('panel.button', no, i, o); },
          rows: function (r) { native('panel.rows', no, r); },
          view: function (k, o) { native('panel.view', no, k, o); },
          live: function (k, args, env) { native('panel.live', no, k, [].concat(args).map(String), env || {}); },
          say: function (k) { native('panel.say', no, k, [].slice.call(arguments, 1).map(function (x) { return String(x).replace(/[\t\r\n]/g, ' '); }).join('\t')); },
          picked: function (k) { return native('panel.picked', no, k) || []; },
          look: function (k, o) { native('panel.look', no, k, o); },
          focus: function (k) { native('panel.focus', no, k); },
          front: function () { native('panel.front', no); },
          get seen() { return native('panel.seen', no) === true; },
          get peeking() { return native('panel.peeking', no) === true; },
          get folder() { return native('panel.folder', no) || ''; },
          close: function () { native('panel.close', no); }
        };
        function run(f, v) { if (!f) return; var r = f(v, p); if (r && typeof r.then === 'function') r.then(null, report); }
        var bs = o.buttons || [];
        no = native('panel.open', { title: o.title, height: o.height, dock: o.dock, icon: o.icon, fields: o.fields || [], views: o.views, peek: !!o.peek, buttons: bs.map(function (b) { return b.label; }) },
          reg(function (i, v) { run(bs[i].run, v); }), reg(function (v) { run(o.change, v); }), reg(function () { if (o.close) o.close(); }), reg(o.cell && function (k, v) { var r = o.cell(k, v, p); if (r && typeof r.then === 'function') r.then(null, report); }), o.rows || null, id,
          reg(o.view && function (what, k, ids, more) { var r = o.view(what, k, ids, more, p); if (r && typeof r.then === 'function') r.then(null, report); }));
        run(o.change, p.values);
        return p;
      },
)JS" LR"JS(      listTab: function (o) {
        var k = id + '|' + o.key;
        native('list.reg', k, o.icon || '', o.empty || '', reg(function (again) { var r = o.fill && o.fill(again); if (r && typeof r.then === 'function') r.then(null, report); }));
        return {
          id: k,
          open: function (front) { native('list.open', k, o.title, o.dock || '', front !== false); },
          fill: function (items, groups, x) { native('list.fill', k, items, groups || [], !!(x && x.keep)); },
          sift: function (x) { return native('list.sift', k, x || {}) || 0; },
          close: function () { native('list.close', k); },
          get selected() { return native('list.items', k, 1); },
          get items() { return native('list.items', k, 0); },
          get tiles() { return native('list.items', k, 2); },
          get isOpen() { return native('list.state', k).open; },
          get seen() { return native('list.state', k).seen; },
          get active() { return native('list.state', k).active; }
        };
      },
      pictures: function (o) {  // for files that Windows has no thumbnail of
        native('pictures.reg', [].concat(o.types), reg(function (path, to) { new Promise(function (ok) { ok(o.make(path, to)); }).then(function () { native('pictures.made', path, to); }, function (e) { native('pictures.made', path, to); report(e); }); }));
      },
      pickFolder: function (from) { return native('pickfolder', from || ''); },
      choose: function (items, o) { return native('choose', items, o && o.at || ''); },
      settings: {
        get: function (k, d) { var v = native('settings.get')[k]; return v === undefined || v === null ? d : v; },
        set: function (k, v) { native('settings.set', k, v); }
      },
      mark: function (p, o) { native('mark', p, o && o.color || '', o && o.icon || ''); },
      markRule: function (pattern, o) { native('markrule', pattern, o.color || '', o.icon || ''); },
      find: function (o) {
        o = Object.assign({}, o, { dirs: [].concat(o.dirs || []) });
        if (o.progress) o.progress = reg(o.progress);
        return job('find', o);
      },
      hash: function (p, kind) { return job('hash', p, kind || 'sha256'); },
      property: function (p, name) { return job('getprop', p, name); },
      setProperty: function (p, name, v) { native('setprop', p, name, String(v)); },
      meta: function (p) { return later('meta', p); },
      setMeta: function (list, label) { return later('setmeta', [].concat(list), label || ''); },
      attributes: function (p, o) { native('attributes', p, o); },
      link: function (target, at, kind) { native('link', target, at, kind || 'shortcut'); },
      convertImage: function (from, to, o) { return job('image', from, to, o || {}); },
      joinFiles: function (parts, to) { return job('join', parts, to); },
      splitFile: function (p, size, dir) { return job('split', p, size, dir); },
      copyAs: function (pairs) { return later('pairs', 'copy', pairs); },
      moveAs: function (pairs) { return later('pairs', 'move', pairs); },
      renameAll: function (pairs) { return native('renameall', pairs); },
      made: function (label, paths) { native('made', label, [].concat(paths)); },
      stop: function () { native('stop', id); },
      wallpaper: function (p) { native('wallpaper', p); },
      toast: function (t) { native('toast', String(t)); },
      ask: function (title, def) { return native('ask', title, def || ''); },
      confirm: function (t) { return native('confirm', t); },
      log: function () { native('log', id, [].map.call(arguments, function (x) { return typeof x === 'string' ? x : JSON.stringify(x); }).join(' ')); },
      act: function (name) { native('act', name); },
      get buttons() { return native('buttons'); },
      get usualToolbars() { return native('usualbars'); },
      get dataFolder() { return native('datadir'); },
      get clipboard() { return native('clip.get'); }, set clipboard(t) { native('clip.set', String(t)); },
      listFile: function (paths) { return native('listfile', paths); },
      readText: function (p) { return native('read', p); },
      writeText: function (p, t) { native('write', p, String(t)); },
      exists: function (p) { return native('exists', p); },
      list: function (p) { return native('list', p); },
      rename: function (a, b) { native('rename', a, b); },
      mkdir: function (p) { native('mkdir', p); },
      copy: function (paths, dir) { return later('fileop', 'copy', [].concat(paths), dir); },
      move: function (paths, dir) { return later('fileop', 'move', [].concat(paths), dir); },
      trash: function (paths) { return later('fileop', 'trash', [].concat(paths), ''); },
      pipe: function (name, text) { return native('pipe', name, String(text)); },
      env: function (n) { return native('env', n); },
      formatSize: function (n) { return native('fmtsize', n); },
      folderSize: function (p) { return later('foldersize', p); },
      startup: function (on) { return native('startup', on); },
      opensFolders: function (on) { return native('folders', on); },
      admin: function (on) { return native('admin', on); },
      disk: function (p) { return native('disk', p); },
      everything: function (q, o) { o = o || {}; return later('everything', q, o.max || 5000, (o.matchCase ? 1 : 0) | (o.wholeWords ? 2 : 0) | (o.matchPath ? 4 : 0) | (o.matchAccents ? 16 : 0)); },
      sleep: function (ms) { return later('sleep', ms); },
      store: {
        get: function (k, d) { var v = native('store.get', id, k); return v === null ? d : v; },
        set: function (k, v) { native('store.set', id, k, v); }
      },
      test: function (op) { return native.apply(null, ['test.' + op].concat([].slice.call(arguments, 1))); }
    };
    return app;
  };
})(this);
)JS";

class Script {
    JsRuntimeHandle rt = JS_INVALID_RUNTIME_HANDLE;
    JsContextRef ctx = JS_INVALID_REFERENCE;
    JsSourceContext src = 1;
    std::deque<JsValueRef> tasks;
    int depth = 0;
    std::atomic<ULONGLONG> deadline{ 0 };
    std::atomic<bool> quit{ false };
    std::thread dog;
    static constexpr ULONGLONG LIMIT = 5000;  // a frozen addon is interrupted after this

    static wstring Text(JsValueRef v) {
        JsValueRef s;
        const wchar_t* p;
        size_t n;
        return JsConvertValueToString(v, &s) == JsNoError && JsStringToPointer(s, &p, &n) == JsNoError ? wstring(p, n) : L"";
    }
    static JsValueRef Str(const wstring& s) { JsValueRef v = JS_INVALID_REFERENCE; JsPointerToString(s.c_str(), s.size(), &v); return v; }
    static JsValueRef CALLBACK Native(JsValueRef, bool, JsValueRef* a, unsigned short n, void* self) {
        auto* me = (Script*)self;
        ULONGLONG old = me->deadline.exchange(0);  // dialogs opened by an addon don't count as frozen
        J r;
        if (n >= 3) r = me->host(Text(a[1]), Parse(Text(a[2])));
        if (old) me->deadline = GetTickCount64() + LIMIT;
        return Str(Dump(r));
    }
    static void CALLBACK OnPromise(JsValueRef task, void* self) { JsAddRef(task, nullptr); ((Script*)self)->tasks.push_back(task); }

    wstring TakeError(JsErrorCode e) {
        if (e == JsNoError) return L"";
        bool off = false;
        if (JsIsRuntimeExecutionDisabled(rt, &off) == JsNoError && off) { JsEnableRuntimeExecution(rt); return L"Stopped: it was busy for more than 5 seconds"; }
        JsValueRef ex, v;
        if (JsGetAndClearException(&ex) != JsNoError) return L"Script error " + std::to_wstring(e);
        wstring msg = Text(ex);
        JsPropertyIdRef id;
        for (auto k : { L"stack", L"line" }) {
            JsGetPropertyIdFromName(k, &id);
            JsValueType t;
            if (JsGetProperty(ex, id, &v) != JsNoError || JsGetValueType(v, &t) != JsNoError || t == JsUndefined) continue;
            if (!wcscmp(k, L"line")) { double d; if (JsNumberToDouble(v, &d) == JsNoError) msg += L" (line " + std::to_wstring((int)d + 1) + L")"; }
            else msg = Text(v);
            break;
        }
        return msg;
    }
    struct Scope {
        Script& s;
        explicit Scope(Script& x) : s(x) { if (!s.depth++) { JsSetCurrentContext(s.ctx); s.deadline = GetTickCount64() + LIMIT; } }
        ~Scope() { if (!--s.depth) { s.deadline = 0; JsSetCurrentContext(JS_INVALID_REFERENCE); } }
    };
    void Drain() {
        if (depth > 1) return;
        JsValueRef und, r;
        JsGetUndefinedValue(&und);
        while (!tasks.empty()) {
            JsValueRef t = tasks.front();
            tasks.pop_front();
            auto e = TakeError(JsCallFunction(t, &und, 1, &r));
            JsRelease(t, nullptr);
            if (!e.empty()) onError(e);
        }
    }
public:
    std::function<J(const wstring&, const J&)> host;
    std::function<void(const wstring&)> onError;
    bool busy() const { return depth > 0; }

    bool Start() {
        if (JsCreateRuntime(JsRuntimeAttributeAllowScriptInterrupt, nullptr, &rt) != JsNoError || JsCreateContext(rt, &ctx) != JsNoError) return false;
        JsAddRef(ctx, nullptr);
        quit = false;
        dog = std::thread([this] {
            while (!quit) {
                Sleep(100);
                ULONGLONG d = deadline;
                if (d && GetTickCount64() > d) { deadline = 0; JsDisableRuntimeExecution(rt); }
            }
        });
        wstring err;
        {
            Scope s(*this);
            JsSetPromiseContinuationCallback(OnPromise, this);
            JsValueRef g, f;
            JsPropertyIdRef id;
            JsGetGlobalObject(&g);
            JsCreateFunction(Native, this, &f);
            JsGetPropertyIdFromName(L"__native", &id);
            JsSetProperty(g, id, f, true);
        }
        return Eval(kPrelude, L"prelude", err);
    }
    void Stop() {
        quit = true;
        if (dog.joinable()) dog.join();
        tasks.clear();
        JsSetCurrentContext(JS_INVALID_REFERENCE);
        if (rt != JS_INVALID_RUNTIME_HANDLE) JsDisposeRuntime(rt);
        rt = JS_INVALID_RUNTIME_HANDLE;
    }
    bool Eval(const wstring& code, const wstring& name, wstring& err) {
        Scope s(*this);
        JsValueRef r;
        err = TakeError(JsRunScript(code.c_str(), src++, name.c_str(), &r));
        Drain();
        return err.empty();
    }
    J Call(int id, const J& args) {
        if (!id) return J();
        Scope s(*this);
        JsValueRef g, f, r, a[3];
        JsPropertyIdRef pid;
        JsGetGlobalObject(&g);
        JsGetPropertyIdFromName(L"__call", &pid);
        JsGetProperty(g, pid, &f);
        a[0] = g;
        JsIntToNumber(id, &a[1]);
        a[2] = Str(Dump(args));
        auto e = TakeError(JsCallFunction(f, a, 3, &r));
        J out;
        if (e.empty()) out = Parse(Text(r)); else onError(e);
        Drain();
        return out;
    }
};
