# crash_test.py [plugin.fst]: does a crash inside a plugin end up in Pulp's crash report? ENDS the test FL "A".
# Needs FL "A" alone (flrun.py / restart_test.ps1) and a pulp.exe that shows it (it takes the first FL with the engine).
# Loads an effect on the master and lets one of FL's windows run code in its DLL that reads a bad address, from FL's
# message loop, like a plugin's own window would. Then: Pulp's log, and the dump next to it.
import ctypes, glob, os, re, struct, sys, time
import fl
from mk import *

a = probe(A)
u, k = ctypes.windll.user32, ctypes.windll.kernel32
adr = lambda f: ctypes.cast(f, ctypes.c_void_p).value            # (system DLLs: the same address in every process)
FST = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.environ['USERPROFILE'],
    r'Documents\Image-Line\FL Studio\Presets\Plugin database\Installed\Effects\VST3\SPAN.fst')

def module(pid, name):                                          # (base, path) of a DLL in pid
    ps = ctypes.WinDLL('kernel32'); n = ctypes.c_ulong(); hs = (ctypes.c_void_p * 2048)()
    h = ctypes.c_void_p(ps.OpenProcess(0x410, False, pid))
    ps.K32EnumProcessModules(h, hs, ctypes.sizeof(hs), ctypes.byref(n))
    for m in hs[:n.value // 8]:
        b = ctypes.create_unicode_buffer(600); ps.K32GetModuleFileNameExW(h, ctypes.c_void_p(m), b, 600)
        if os.path.basename(b.value).lower() == name.lower(): return m, b.value

def crash_in(name):                                             # -> the address that will fault
    base, path = module(A, name)
    d = open(path, 'rb').read(); pe = struct.unpack_from('<I', d, 0x3c)[0]
    n, opt = struct.unpack_from('<H', d, pe + 6)[0], struct.unpack_from('<H', d, pe + 20)[0]
    for i in range(n):
        s = pe + 24 + opt + 40 * i; va_, sz, raw = struct.unpack_from('<III', d, s + 12)
        if d[s:s + 5] != b'.text': continue
        o = d.find(bytes.fromhex('488b4108c3'), raw, raw + sz)   # mov rax, [rcx+8]; ret (rcx: the window's handle)
        if o >= 0: at = base + va_ + o - raw; break
    t = a.alloc(64); a.w(t, struct.pack('<IIHhhhhHHH', 0x80000000, 0, 0, 0, 0, 0, 0, 0, 0, 0) + bytes(8))   # an empty, hidden dialog
    w = a.call(va(a, adr(u.CreateDialogIndirectParamW)), 0, t, 0, 0, 0) & 0xffffffff
    a.call(va(a, adr(u.SetWindowLongPtrW)), w, -4 & (1 << 64) - 1, at)
    return w, at

if __name__ == '__main__':
    a.call(V(a, 'LOADPRESET'), a.mkstr(FST), 48, a.q(mix_rec(a, 0) + MIX_SLOTS + 8 * 8), 1); time.sleep(4)
    dll = os.path.splitext(os.path.basename(FST))[0] + '.vst3'
    pos = os.path.getsize(LOG); w, at = crash_in(dll); t0 = time.time()
    print('window %x, %s will fault at %016X' % (w, dll, at)); u.PostMessageW(w, 0x0400, 0, 0)
    time.sleep(6)
    with open(LOG, 'rb') as f: f.seek(pos); new = f.read().decode('utf-8', 'replace').splitlines()
    print('\n'.join(l[:170] for l in new if 'FAULT' in l or 'CRASH' in l or 'MODULE' in l) or 'no FAULT line')
    for f in glob.glob(os.path.join(os.environ['TEMP'], 'pulp_*%d*.dmp' % A)): print(os.path.basename(f), os.path.getsize(f))
    print('FL windows:', [(x[2], x[3][:60]) for x in fl.windows((A,))])
