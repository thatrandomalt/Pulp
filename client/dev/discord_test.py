# The Discord status (launcher/discord.h) of a real pulp.exe and FL, against a stand-in for Discord on a pipe of its own.
#   python discord_test.py <folder of a test build> <port of a running server>
# The test build: client\build.bat with CL=/FI<a header with this line>:
#   #define DISCORD_PIPE L"\\\\.\\pipe\\pulp-test-discord-%d"
# No other FL may run (Pulp would take it). Starts pulp.exe and FL and stops only those; pulp.ini is put back.
# Start it from PowerShell (flrun.py says why).
import ctypes, ctypes.wintypes as W, json, os, re, struct, subprocess, sys, threading, time

k, u = ctypes.WinDLL('kernel32', use_last_error=True), ctypes.WinDLL('user32')
k.CreateNamedPipeW.restype = W.HANDLE
for f in ('ConnectNamedPipe', 'PeekNamedPipe', 'ReadFile', 'WriteFile', 'CloseHandle'): getattr(k, f).argtypes = [ctypes.c_void_p] * {'ConnectNamedPipe': 2, 'PeekNamedPipe': 6, 'CloseHandle': 1}.get(f, 0) or None
exe, port = os.path.join(os.path.abspath(sys.argv[1]), 'pulp.exe'), sys.argv[2]
ini = os.path.join(os.environ['APPDATA'], 'Pulp', 'pulp.ini')
log = os.path.join(os.environ['TEMP'], 'pulp_engine.log')
app = re.search(r'define PULP_DISCORD_APP "(\d+)"', open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'launcher', 'discord.h'), encoding='utf-8').read()).group(1)
got, out, fails, drop = [], [], 0, threading.Event()             # got: 'open', 'closed' or (opcode, text)

def server():
    while True:
        p = k.CreateNamedPipeW(r'\\.\pipe\pulp-test-discord-3', 3, 0, 1, 65536, 65536, 0, None)
        k.ConnectNamedPipe(p, None); got.append('open')
        buf, n = b'', W.DWORD()
        while k.PeekNamedPipe(p, None, 0, None, ctypes.byref(n), None) and not drop.is_set():
            if out: d = out.pop(0); k.WriteFile(W.HANDLE(p), d, W.DWORD(len(d)), ctypes.byref(W.DWORD()), None)
            if not n.value: time.sleep(0.02); continue
            b = ctypes.create_string_buffer(n.value); r = W.DWORD()
            k.ReadFile(W.HANDLE(p), b, n, ctypes.byref(r), None); buf += b.raw[:r.value]
            while len(buf) >= 8 and len(buf) >= 8 + struct.unpack('<I', buf[4:8])[0]:
                op, ln = struct.unpack('<II', buf[:8]); got.append((op, buf[8:8 + ln].decode())); buf = buf[8 + ln:]
                if op == 0: out.append(frame(1, '{"cmd":"DISPATCH","evt":"READY"}'))
                if op == 1: out.append(frame(1, '{"cmd":"SET_ACTIVITY","data":"%s"}' % ('x' * 3000)))    # (longer than Pulp's buffer)
        k.CloseHandle(p); drop.clear(); got.append('closed')
def frame(op, t): return struct.pack('<II', op, len(t)) + t.encode()

def wait(name, fn, secs):
    global fails
    t0 = time.time()
    while not (r := fn()) and time.time() - t0 < secs: time.sleep(0.1)
    fails += not r
    print('%-60s %s' % (name, 'OK' if r else 'FAIL  %r' % got[-4:]), flush=True)
    return r
def acts(since=0): return [json.loads(g[1])['args'] for g in got[since:] if isinstance(g, tuple) and g[0] == 1]
def last(text, since=0): a = acts(since); return a[-1] if a and a[-1]['activity']['state'] == text else None
def shows(text): a = acts(); return a and a[-1]['activity']['details'] == text

def windows(pid):
    r = []
    def cb(h, _):
        q = W.DWORD(); u.GetWindowThreadProcessId(h, ctypes.byref(q))
        if q.value == pid and u.IsWindowVisible(h): r.append(h)
        return True
    u.EnumWindows(ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)(cb), 0)
    return r
def texts(pid):                                                  # what pid's windows say (a failed step: the box in the way)
    r = []
    def cb(h, _):
        b = ctypes.create_unicode_buffer(300); u.SendMessageW(h, 0x000D, 300, b); r.append(b.value); return True
    for w in windows(pid): cb(w, 0); u.EnumChildWindows(w, ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)(cb), 0)
    return [t for t in r if t]
def find(pid, ctl):                                              # pid's dialog that has control ctl
    return next((h for h in windows(pid) if u.GetDlgItem(h, ctl)), None)
def person(n):                                                   # someone else in the session: server\node_modules' ws
    js = ("const w=new (require('ws'))('ws://localhost:%s');w.on('open',()=>w.send(JSON.stringify({t:'join_room',room:'PULP',password:'',"
          "caps:['notes.merge'],user:{id:'raw-%d',name:'Raw%d'}})));setTimeout(()=>process.exit(),600000);if(%d==1)setTimeout(()=>"    # (1 sets the tempo)
          "w.send(JSON.stringify({t:'op',op:{kind:'param.set',id:0x40000005,v:123456}})),2000)" % (port, n, n, n))
    return subprocess.Popen(['node', '-e', js], cwd=os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'server'))

J_URL, J_PW, J_REMEMBER, J_JOIN, M_SONG, M_SETTINGS, S_DISCORD, S_DCSONG, P_LIST = 1110, 1111, 1112, 1113, 1115, 1119, 1138, 1139, 1140   # pulp_res.h
os.environ['PULP_PROJECTS_DIR'] = os.path.join(os.environ['TEMP'], 'discord_test_%d' % time.time())      # (the song it names goes there)
def fits(box):                                                   # a checkbox: does its text fit?
    dc, rc, sz, t = u.GetDC(box), W.RECT(), W.SIZE(), ctypes.create_unicode_buffer(200)
    u.GetWindowTextW(box, t, 200); g = ctypes.WinDLL('gdi32'); g.SelectObject.argtypes = [ctypes.c_void_p] * 2
    g.CreateFontW.restype = ctypes.c_void_p; g.SelectObject(dc, g.CreateFontW(-12, *[0] * 3, 400, *[0] * 3, 1, *[0] * 4, 'Segoe UI'))   # 9 pt, pulp.rc's
    g.GetTextExtentPoint32W(W.HDC(dc), t, len(t.value), ctypes.byref(sz)); u.GetClientRect(box, ctypes.byref(rc)); u.ReleaseDC(box, dc)
    return t.value and sz.cx + rc.bottom + 6 <= rc.right
keep, pulp, flpid, people = open(ini, 'rb').read(), None, None, []
try:
    threading.Thread(target=server, daemon=True).start()
    start = os.path.getsize(log) if os.path.exists(log) else 0
    pulp = subprocess.Popen([exe])
    m = wait('pulp.exe opens', lambda: find(pulp.pid, J_JOIN), 15)
    time.sleep(1.5)
    wait('not in a session: Discord isn\'t even contacted', lambda: not got, 0)
    u.SendMessageW(u.GetDlgItem(m, J_URL), 0x000C, 0, ctypes.c_wchar_p('localhost:' + port))
    u.SendMessageW(u.GetDlgItem(m, J_PW), 0x000C, 0, ctypes.c_wchar_p(''))
    u.PostMessageW(m, 0x0111, J_JOIN, 0)
    t0 = time.time()
    while not (box := find(pulp.pid, P_LIST)) and time.time() - t0 < 2: time.sleep(0.1)
    if box: u.PostMessageW(box, 0x0111, 1, 0)                    # (auto_attach=0: "Which FL Studio?" OK = a new one)
    def fl_pid():
        if not os.path.exists(log): return None
        r = re.search(rb'\[(\d+)\] === Pulp', open(log, 'rb').read()[start:])
        return r and int(r.group(1))
    if not wait('Join starts FL', fl_pid, 20): print(texts(pulp.pid)); sys.exit(1)
    flpid = fl_pid()
    a = wait('joined: a status, alone', lambda: last('Waiting for others'), 60)
    if not a: print(texts(pulp.pid)); sys.exit(1)
    print('   ', got[1], a)
    wait('...the handshake has the application ID', lambda: got[1] == (0, '{"v":1,"client_id":"%s"}' % app), 0)
    wait('...from pulp.exe, started just now', lambda: a and a['pid'] == pulp.pid and abs(a['activity']['timestamps']['start'] - time.time()) < 60, 0)
    wait('...and nothing else in it', lambda: a and set(a['activity']) == {'details', 'state', 'timestamps'}, 0)
    people.append(person(1)); wait('someone joins', lambda: last('With 1 other'), 15)
    n = len(acts()); people += [person(2), person(3)]
    wait('two more at once', lambda: last('With 3 others'), 15)
    wait('...in at most two updates', lambda: len(acts()) - n <= 2, 0)
    out.append(frame(3, '{"p":7}')); wait('Discord\'s ping is answered', lambda: (4, '{"p":7}') in got, 9)   # (up to a 5 s gap and a 2 s look)
    n = len(got); drop.set()
    b = wait('Discord restarts: the status comes back', lambda: last('With 3 others', n), 25)
    wait('...with the same start time', lambda: b and b['activity']['timestamps'] == a['activity']['timestamps'], 0)
    u.PostMessageW(m, 0x0111, M_SETTINGS, 0)
    s = wait('Settings opens', lambda: find(pulp.pid, S_DISCORD), 5); box = u.GetDlgItem(s, S_DISCORD)
    wait('...its box is ticked', lambda: u.SendMessageW(box, 0x00F0, 0, 0) == 1, 0)
    song = u.GetDlgItem(s, S_DCSONG)
    wait('...the texts fit', lambda: fits(box) and fits(song), 0)
    wait('...the song\'s name and tempo are off, and not shown', lambda: u.SendMessageW(song, 0x00F0, 0, 0) == 0 and shows('In an FL Studio session'), 0)
    u.SendMessageW(song, 0x00F5, 0, 0); wait('ticked: the tempo someone else set (untitled: no name)', lambda: shows('In an FL Studio session \u00b7 123.456 BPM'), 12)
    u.SendMessageW(u.GetDlgItem(s, M_SONG), 0x000C, 0, ctypes.c_wchar_p('\u00dcn\u00ef \U0001f3b5 song')); u.PostMessageW(s, 0x0111, 1, 0)
    wait('the song gets a name: that too', lambda: shows('\u00dcn\u00ef \U0001f3b5 song \u00b7 123.456 BPM'), 20)
    u.PostMessageW(m, 0x0111, M_SETTINGS, 0)
    s = wait('Settings again', lambda: find(pulp.pid, S_DISCORD), 5); box, song = u.GetDlgItem(s, S_DISCORD), u.GetDlgItem(s, S_DCSONG)
    wait('...the song\'s box is still ticked', lambda: u.SendMessageW(song, 0x00F0, 0, 0) == 1, 0)
    u.SendMessageW(song, 0x00F5, 0, 0); wait('unticked: name and tempo go', lambda: shows('In an FL Studio session'), 12)
    n = len(got); u.SendMessageW(box, 0x00F5, 0, 0); wait('unticked: the status goes', lambda: 'closed' in got[n:], 8)
    wait('...and pulp.ini says so', lambda: 'discord=0' in open(ini, encoding='utf-16').read(), 1)
    n = len(got); u.SendMessageW(box, 0x00F5, 0, 0); wait('ticked again: it\'s back', lambda: last('With 3 others', n), 12)
    u.PostMessageW(s, 0x0111, 1, 0); time.sleep(1)
    n = len(got); u.PostMessageW(m, 0x0111, J_JOIN, 0); wait('Disconnect: the status goes', lambda: 'closed' in got[n:], 10)
finally:
    for p in people + ([pulp] if pulp else []): p.kill()
    if flpid: subprocess.run(['taskkill', '/F', '/PID', str(flpid)], capture_output=True)
    time.sleep(1); open(ini, 'wb').write(keep)
print('%d failed' % fails)
