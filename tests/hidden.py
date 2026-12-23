"""Runs a program on its own invisible desktop, so real window drawing can be tested without showing anything.
Usage: hidden.py SECONDS PROGRAM [ARGS...]"""
import ctypes, os, subprocess, sys
from ctypes import wintypes as w
u, k = ctypes.WinDLL('user32', use_last_error=True), ctypes.WinDLL('kernel32', use_last_error=True)
class SI(ctypes.Structure):
    _fields_ = [('cb', w.DWORD), ('r', w.LPWSTR), ('desk', w.LPWSTR), ('title', w.LPWSTR)] + [(n, w.DWORD) for n in 'x y cx cy ccx ccy fill flags'.split()] + [('show', w.WORD), ('cb2', w.WORD), ('r2', ctypes.c_void_p), ('i', w.HANDLE), ('o', w.HANDLE), ('e', w.HANDLE)]
class PI(ctypes.Structure):
    _fields_ = [('p', w.HANDLE), ('t', w.HANDLE), ('pid', w.DWORD), ('tid', w.DWORD)]
u.CreateDesktopW.restype = w.HANDLE
u.CreateDesktopW.argtypes = [w.LPCWSTR, ctypes.c_void_p, ctypes.c_void_p, w.DWORD, w.DWORD, ctypes.c_void_p]
name = f'TandemTest{os.getpid()}'
desk = u.CreateDesktopW(name, None, None, 0, 0x10000000, None)
if not desk: raise ctypes.WinError(ctypes.get_last_error())
si, pi = SI(desk=name), PI()
si.cb = ctypes.sizeof(si)
cmd = ctypes.create_unicode_buffer(subprocess.list2cmdline(sys.argv[2:]))
if not k.CreateProcessW(None, cmd, None, None, False, 0, None, None, ctypes.byref(si), ctypes.byref(pi)): raise ctypes.WinError(ctypes.get_last_error())
k.WaitForSingleObject.argtypes = [w.HANDLE, w.DWORD]
k.TerminateProcess.argtypes = [w.HANDLE, w.UINT]
if k.WaitForSingleObject(pi.p, int(float(sys.argv[1]) * 1000)):
    k.TerminateProcess(pi.p, 1)
    sys.exit('timed out')
