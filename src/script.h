// Hosts addons on the JavaScript engine that ships with Windows (Chakra, ES2017).
// One bridge function carries everything: native(op, jsonArgs) -> json.
#pragma once
#include "util.h"
#define USE_EDGEMODE_JSRT
#include <jsrt.h>

inline const wchar_t* kPrelude = LR"JS(
(function (g) {
  var cbs = {}, next = 1;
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
  function pane(which) {
    return {
      get path() { return native('pane.path', which); },
      get selected() { return native('pane.items', which, true); },
      get items() { return native('pane.items', which, false); },
      get paths() { return this.selected.map(function (i) { return i.path; }); },
      go: function (p, o) { return native('pane.go', which, p, !!(o && o.newTab)); },
      select: function (names) { native('pane.select', which, [].concat(names)); },
      show: function (title, paths) { native('pane.show', which, title, paths); },
      refresh: function () { native('pane.refresh', which); },
      set filter(t) { native('pane.filter', which, String(t)); },
      set view(v) { native('pane.view', which, v); }
    };
  }
  g.__make = function (id) {
    var app = {
      name: id,
      pane: pane(0), other: pane(1),
      button: function (o) { native('reg.button', id, o.label || '', o.icon || '', o.tip || '', reg(o.run), reg(o.ctrl)); },
      command: function (o) { native('reg.command', id, o.title, o.key || '', reg(o.run)); },
      menu: function (o) { native('reg.menu', id, o.label, reg(o.when), reg(o.run)); },
      search: function (o) { native('reg.search', id, o.hint || 'Search', reg(o.run)); },
      status: function (f) { native('reg.status', id, reg(f)); },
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
      run: function (args, o) { o = o || {}; return later('run', [].concat(args).map(String), o.cwd || '', o.title || '', o.show || 'panel'); },
      open: function (p) { native('open', p); },
      toast: function (t) { native('toast', String(t)); },
      ask: function (title, def) { return native('ask', title, def || ''); },
      confirm: function (t) { return native('confirm', t); },
      log: function () { native('log', id, [].map.call(arguments, function (x) { return typeof x === 'string' ? x : JSON.stringify(x); }).join(' ')); },
      act: function (name) { native('act', name); },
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
      env: function (n) { return native('env', n); },
      formatSize: function (n) { return native('fmtsize', n); },
      folderSize: function (p) { return later('foldersize', p); },
      disk: function (p) { return native('disk', p); },
      everything: function (q, o) { return later('everything', q, o && o.max || 5000); },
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
