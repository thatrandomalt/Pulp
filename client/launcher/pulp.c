// pulp.exe: a window to join a session (starts FL, which connects) or host one on this PC (pulp.exe
// itself is the server, see host.c). FL is started suspended, pulp_engine.dll is loaded into it with
// LoadLibraryW remote-thread injection, then it resumes. On-disk FL is untouched.
// First run (or FL not found, or `pulp.exe --setup`): a setup dialog asks for the
// FL Studio 2026 folder and a user name; both are saved in %APPDATA%\Pulp\pulp.ini.

#include <windows.h>
#include <shobjidl.h>
#include <stdio.h>
#include "../common/pulp_config.h"
#include "../common/pulp_url.h"
#pragma comment(lib, "winhttp.lib")
#include "../common/pulp_res.h"
#include "../common/pulp_version.h"
#include "../common/pulp_zip.h"
#include "host.h"
#include "update.h"
#include "discord.h"
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "dbghelp.lib")
#include <dbghelp.h>
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "uuid.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "comctl32.lib")
#include <uxtheme.h>
#include <dwmapi.h>
#include <commctrl.h>
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' " \
                        "version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

static const wchar_t *DEFAULT_FL_DIR = L"C:\\Program Files\\Image-Line\\FL Studio 2026";

static void fail_box(HWND owner, const wchar_t *fmt, ...) {
    wchar_t msg[1024];
    va_list ap; va_start(ap, fmt); vswprintf_s(msg, 1024, fmt, ap); va_end(ap);
    MessageBoxW(owner, msg, L"Pulp", MB_OK | MB_ICONERROR);
}

// Accepts the install folder or the FL64.exe path itself; normalizes `dir` to the folder.
// Returns 1 if it holds FL Studio 2026 (FL64.exe + FLEngine_x64.dll, version 26.x).
static int check_fl_dir(wchar_t *dir, wchar_t *why, int whycap, wchar_t *ver, int vercap) {
    wchar_t f[MAX_PATH * 2];
    WORD v[4];
    size_t n;
    while ((n = wcslen(dir)) > 0 && (dir[n - 1] == L' ' || dir[n - 1] == L'"')) dir[n - 1] = 0;
    while (dir[0] == L' ' || dir[0] == L'"') memmove(dir, dir + 1, wcslen(dir) * sizeof(wchar_t));
    n = wcslen(dir);
    if (n > 4 && _wcsicmp(dir + n - 4, L".exe") == 0) { wchar_t *s = wcsrchr(dir, L'\\'); if (s) *s = 0; }
    while ((n = wcslen(dir)) > 3 && dir[n - 1] == L'\\') dir[n - 1] = 0;
    ver[0] = 0;
    if (!dir[0]) { swprintf_s(why, whycap, L"Pick the FL Studio 2026 folder."); return 0; }
    {
        DWORD a = GetFileAttributesW(dir);
        if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY)) {
            swprintf_s(why, whycap, L"That folder doesn't exist."); return 0;
        }
    }
    swprintf_s(f, MAX_PATH * 2, L"%s\\FL64.exe", dir);
    if (GetFileAttributesW(f) == INVALID_FILE_ATTRIBUTES) { swprintf_s(why, whycap, L"No FL64.exe in that folder."); return 0; }
    if (!file_version(f, v)) { swprintf_s(why, whycap, L"FL64.exe has no version info - not FL Studio?"); return 0; }
    swprintf_s(ver, vercap, L"%u.%u.%u.%u", v[0], v[1], v[2], v[3]);
    if (v[0] != PULP_FL_MAJOR) {
        swprintf_s(why, whycap, L"FL64.exe there is version %s, not FL Studio 2026 (26.x).", ver); return 0;
    }
    swprintf_s(f, MAX_PATH * 2, L"%s\\FLEngine_x64.dll", dir);
    if (GetFileAttributesW(f) == INVALID_FILE_ATTRIBUTES) { swprintf_s(why, whycap, L"No FLEngine_x64.dll in that folder."); return 0; }
    if (file_version(f, v)) swprintf_s(ver, vercap, L"%u.%u.%u.%u", v[0], v[1], v[2], v[3]);
    why[0] = 0;
    return 1;
}

static void browse_folder(HWND dlg) {
    IFileOpenDialog *fd = NULL;
    IShellItem *it = NULL;
    wchar_t *path = NULL;
    if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&fd)))
        return;
    fd->lpVtbl->SetOptions(fd, FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    fd->lpVtbl->SetTitle(fd, L"Select the FL Studio 2026 folder (contains FL64.exe)");
    if (SUCCEEDED(fd->lpVtbl->Show(fd, dlg)) && SUCCEEDED(fd->lpVtbl->GetResult(fd, &it))) {
        if (SUCCEEDED(it->lpVtbl->GetDisplayName(it, SIGDN_FILESYSPATH, &path))) {
            SetDlgItemTextW(dlg, IDC_FLDIR, path);
            CoTaskMemFree(path);
        }
        it->lpVtbl->Release(it);
    }
    fd->lpVtbl->Release(fd);
}

static void show_fl_info(HWND dlg) {
    wchar_t dir[MAX_PATH * 2], why[256], ver[64], line[320];
    GetDlgItemTextW(dlg, IDC_FLDIR, dir, MAX_PATH * 2);
    if (check_fl_dir(dir, why, 256, ver, 64)) swprintf_s(line, 320, L"\x2714 FL Studio %s found.", ver);
    else swprintf_s(line, 320, L"\x2716 %s", why);
    SetDlgItemTextW(dlg, IDC_FLINFO, line);
}

static void theme_init(HWND dlg);
static LRESULT theme_check(const NMCUSTOMDRAW *cd);
static void theme_button(const DRAWITEMSTRUCT *di);
static void theme_listitem(const DRAWITEMSTRUCT *di);
static INT_PTR theme_color(HWND dlg, UINT m, HDC dc, HWND c);
static INT_PTR CALLBACK setup_proc(HWND dlg, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_DRAWITEM && ((const DRAWITEMSTRUCT *)lp)->CtlType == ODT_BUTTON) { theme_button((const DRAWITEMSTRUCT *)lp); return TRUE; }
    if (m >= WM_CTLCOLORMSGBOX && m <= WM_CTLCOLORSTATIC) return theme_color(dlg, m, (HDC)wp, (HWND)lp);
    switch (m) {
    case WM_INITDIALOG: {
        wchar_t v[MAX_PATH * 2];
        HICON ic = LoadIconW(GetModuleHandleW(NULL), L"IDI_PULP");
        theme_init(dlg);
        if (ic) { SendMessageW(dlg, WM_SETICON, ICON_BIG, (LPARAM)ic); SendMessageW(dlg, WM_SETICON, ICON_SMALL, (LPARAM)ic); }
        pulpcfg_get(L"fl_dir", v, MAX_PATH * 2);
        if (!v[0]) wcscpy_s(v, MAX_PATH * 2, DEFAULT_FL_DIR);
        SetDlgItemTextW(dlg, IDC_FLDIR, v);
        pulpcfg_get(L"name", v, MAX_PATH * 2);
        SetDlgItemTextW(dlg, IDC_NAME, v);
        SendDlgItemMessageW(dlg, IDC_NAME, EM_LIMITTEXT, 64, 0);
        show_fl_info(dlg);
        return TRUE;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_BROWSE: browse_folder(dlg); return TRUE;
        case IDC_FLDIR: if (HIWORD(wp) == EN_CHANGE) show_fl_info(dlg); return TRUE;
        case IDOK: {
            wchar_t dir[MAX_PATH * 2], why[256], ver[64], raw[128], name[PULP_NAME_MAX + 1];
            GetDlgItemTextW(dlg, IDC_FLDIR, dir, MAX_PATH * 2);
            if (!check_fl_dir(dir, why, 256, ver, 64)) {
                fail_box(dlg, L"%s", why);
                SetFocus(GetDlgItem(dlg, IDC_FLDIR));
                return TRUE;
            }
            GetDlgItemTextW(dlg, IDC_NAME, raw, 128);
            if (!pulp_sanitize_name(raw, name, PULP_NAME_MAX + 1)) {
                fail_box(dlg, L"Enter a name with at least one letter or digit.");
                SetFocus(GetDlgItem(dlg, IDC_NAME));
                return TRUE;
            }
            pulpcfg_set(L"fl_dir", dir);
            pulpcfg_set(L"name", name);
            EndDialog(dlg, IDOK);
            return TRUE;
        }
        case IDCANCEL: EndDialog(dlg, IDCANCEL); return TRUE;
        }
        break;
    }
    return FALSE;
}

static int config_ok(void) {
    wchar_t dir[MAX_PATH * 2], name[128], why[256], ver[64];
    pulpcfg_get(L"fl_dir", dir, MAX_PATH * 2);
    pulpcfg_get(L"name", name, 128);
    return name[0] && check_fl_dir(dir, why, 256, ver, 64);
}

// The room picked in the room browser, on the server g_joinUrl. Join / Connect go back to it while the
// address stays the same; empty: the server's default room.
static wchar_t g_joinUrl[512], g_joinRoom[40], g_joinRoomPw[256];
static int g_joinMerge;                               // a new room: it merges notes
static int g_roomEnvSet;                              // (PULP_ROOM is a dev shortcut too: only undo our own)

// Start FL with the engine. url (optional): the engine connects to it right away, with pw.
// gui (optional): this window, which then gets FL's status and log. Returns FL's process handle
// (the caller closes it), NULL if FL didn't start.
static HANDLE launch(const wchar_t *flDir, const wchar_t *url, const wchar_t *pw, HWND gui) {
    wchar_t fl[MAX_PATH * 2], dll[MAX_PATH], gv[32];
    // the child inherits these (the engine reads PULP_AUTOCONNECT / PULP_PASSWORD / PULP_GUI at start)
    SetEnvironmentVariableW(L"PULP_AUTOCONNECT", url && url[0] ? url : NULL);
    SetEnvironmentVariableW(L"PULP_PASSWORD", url && url[0] && pw ? pw : NULL);
    if ((url && url[0] && g_joinRoom[0]) || g_roomEnvSet) {
        g_roomEnvSet = url && url[0] && g_joinRoom[0];
        SetEnvironmentVariableW(L"PULP_ROOM", g_roomEnvSet ? g_joinRoom : NULL);
        SetEnvironmentVariableW(L"PULP_ROOM_PASSWORD", g_roomEnvSet && g_joinRoomPw[0] ? g_joinRoomPw : NULL);
        SetEnvironmentVariableW(L"PULP_NOTES_MODE", g_roomEnvSet && g_joinMerge ? L"merge" : NULL);
    }
    swprintf_s(gv, 32, L"%llx", (unsigned long long)(uintptr_t)gui);
    SetEnvironmentVariableW(L"PULP_GUI", gui ? gv : NULL);

    // any FL 2026 build: the engine finds FL's functions by signature, and turns sync off (and says so
    // in this window) if it can't
    swprintf_s(fl, MAX_PATH * 2, L"%s\\FL64.exe", flDir);

    // engine DLL sits next to pulp.exe
    GetModuleFileNameW(NULL, dll, MAX_PATH);
    wchar_t *slash = wcsrchr(dll, L'\\');
    if (slash) wcscpy_s(slash + 1, MAX_PATH - (size_t)(slash + 1 - dll), L"pulp_engine.dll");
    if (GetFileAttributesW(dll) == INVALID_FILE_ATTRIBUTES) {
        fail_box(gui, L"pulp_engine.dll was not found next to pulp.exe:\n%s", dll);
        return NULL;
    }

    STARTUPINFOW si; PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));

    // FL's working directory = its install folder, as when started from its own shortcut
    if (!CreateProcessW(fl, NULL, NULL, NULL, FALSE, CREATE_SUSPENDED, NULL, flDir, &si, &pi)) {
        SetEnvironmentVariableW(L"PULP_PASSWORD", NULL);
        fail_box(gui, L"Could not start FL Studio (error %lu):\n%s", GetLastError(), fl);
        return NULL;
    }
    SetEnvironmentVariableW(L"PULP_PASSWORD", NULL);     // FL has its copy

    SIZE_T nbytes = (wcslen(dll) + 1) * sizeof(wchar_t);
    void *remote = VirtualAllocEx(pi.hProcess, NULL, nbytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote || !WriteProcessMemory(pi.hProcess, remote, dll, nbytes, NULL)) {
        fail_box(gui, L"Could not load the Pulp engine into FL (alloc/write error %lu).", GetLastError());
        TerminateProcess(pi.hProcess, 1); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return NULL;
    }

    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    LPTHREAD_START_ROUTINE loadlib = (LPTHREAD_START_ROUTINE)GetProcAddress(k32, "LoadLibraryW");
    HANDLE th = CreateRemoteThread(pi.hProcess, NULL, 0, loadlib, remote, 0, NULL);
    if (!th) {
        fail_box(gui, L"Could not load the Pulp engine into FL (CreateRemoteThread error %lu).", GetLastError());
        TerminateProcess(pi.hProcess, 1); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return NULL;
    }
    WaitForSingleObject(th, 15000);

    ResumeThread(pi.hThread);

    VirtualFreeEx(pi.hProcess, remote, 0, MEM_RELEASE);
    CloseHandle(th); CloseHandle(pi.hThread);
    return pi.hProcess;
}

// ---- an FL that was opened without Pulp ----
// Started from its own shortcut, FL has no engine. Join / Connect then loads the engine into it (the
// same LoadLibraryW remote thread as launch(), just later) instead of starting a second FL; the
// engine settles, its task window appears and gets the connect from this window. Also the way round
// FL starting badly with the engine already in it (reported under Wine).
static DWORD plain_fl_pid(void) {                  // an FL main window whose process has no engine
    HWND w = NULL;
    while ((w = FindWindowExW(NULL, w, L"TFruityLoopsMainForm", NULL)) != NULL) {
        DWORD pid = 0, ep = 0;
        HWND e = NULL;
        int has = 0;
        GetWindowThreadProcessId(w, &pid);
        while (!has && (e = FindWindowExW(HWND_MESSAGE, e, L"PulpTasks", NULL)) != NULL) { GetWindowThreadProcessId(e, &ep); has = ep == pid; }
        if (!has) return pid;
    }
    return 0;
}
static HWND engine_window_of(DWORD pid) {
    HWND e = NULL;
    while ((e = FindWindowExW(HWND_MESSAGE, e, L"PulpTasks", NULL)) != NULL) {
        DWORD ep = 0;
        GetWindowThreadProcessId(e, &ep);
        if (ep == pid) return e;
    }
    return NULL;
}
// Load the engine into a running FL. Returns its process handle (the caller tracks it) or NULL.
static HANDLE attach_engine(DWORD pid, HWND gui) {
    wchar_t dll[MAX_PATH], *slash;
    HANDLE p, th;
    void *remote;
    SIZE_T nbytes;
    GetModuleFileNameW(NULL, dll, MAX_PATH);
    if ((slash = wcsrchr(dll, L'\\')) != NULL) wcscpy_s(slash + 1, MAX_PATH - (size_t)(slash + 1 - dll), L"pulp_engine.dll");
    if (GetFileAttributesW(dll) == INVALID_FILE_ATTRIBUTES) { fail_box(gui, L"pulp_engine.dll was not found next to pulp.exe:\n%s", dll); return NULL; }
    p = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ | PROCESS_QUERY_INFORMATION |
                    PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_DUP_HANDLE | SYNCHRONIZE, FALSE, pid);
    if (!p) { fail_box(gui, L"Could not open the running FL (error %lu). Close it and Join again: Pulp then starts FL itself.", GetLastError()); return NULL; }
    nbytes = (wcslen(dll) + 1) * sizeof(wchar_t);
    remote = VirtualAllocEx(p, NULL, nbytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    th = remote && WriteProcessMemory(p, remote, dll, nbytes, NULL)
             ? CreateRemoteThread(p, NULL, 0, (LPTHREAD_START_ROUTINE)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"), remote, 0, NULL)
             : NULL;
    if (!th) {
        fail_box(gui, L"Could not load the Pulp engine into the running FL (error %lu).", GetLastError());
        if (remote) VirtualFreeEx(p, remote, 0, MEM_RELEASE);
        CloseHandle(p);
        return NULL;
    }
    WaitForSingleObject(th, 15000);
    VirtualFreeEx(p, remote, 0, MEM_RELEASE);
    CloseHandle(th);
    return p;
}

// ---------------- main window: join or host, and FL's status ----------------
// Join: FL starts and connects to the address; while our FL runs, the button connects or
// disconnects it instead. Host: pulp.exe itself is the server (host.c), on this PC's port,
// optionally opened on the router with UPnP; the window has to stay open while hosting (closing
// it ends the session for everyone). The window stays open with FL too: the engine reports its
// status (connection, who is where, sample transfers) and a log here, and takes Connect /
// Disconnect from here (WM_COPYDATA: the engine's "Pulp window link"). Nothing of Pulp is drawn
// into FL's own UI.
#define WM_UPNP_DONE (WM_APP + 0x50)     // wParam: 1 = port opened; lParam: malloc'd public address (or NULL)
#define WM_FL_EXITED (WM_APP + 0x51)     // wParam: the process handle that ended
#define WM_ALERT     (WM_APP + 0x52)     // lParam: malloc'd text for a popup (receiver frees)
#define WM_UPDATE    (WM_APP + 0x53)     // lParam: malloc'd UpdRelease, a newer Pulp (update.h; receiver frees)
static HINSTANCE g_inst;
static int g_hostPort, g_upnpOn;
static wchar_t g_lan[64];
static HANDLE g_flProc;                  // our FL (one at a time)
static HWND g_engine;                    // its engine (task window), once it has reported
static int g_netState = NET_OFF;         // as it last reported
static DWORD g_flPid;                    // our FL (the last one: Export log takes its lines)
static wchar_t g_song[MAX_PATH];         // the song it has open ("" = untitled) and its tempo * 1000 (0 = not known yet)
static unsigned g_songBpm;

static int fl_running(void) { return g_flProc && WaitForSingleObject(g_flProc, 0) == WAIT_TIMEOUT; }
static DWORD WINAPI fl_watch(LPVOID p) {
    HANDLE *a = (HANDLE *)p;              // { process (our duplicate), window, id }
    WaitForSingleObject(a[0], INFINITE);
    PostMessageW((HWND)a[1], WM_FL_EXITED, (WPARAM)a[2], 0);
    CloseHandle(a[0]);
    free(a);
    return 0;
}
// From now on proc (owned) is our FL: its exit is reported to the window, and a hang of it saved.
static DWORD WINAPI hang_watch(LPVOID p);
static void fl_track(HWND dlg, HANDLE proc) {
    HANDLE *a = (HANDLE *)malloc(3 * sizeof(HANDLE)), *h = (HANDLE *)malloc(2 * sizeof(HANDLE));
    if (g_flProc) CloseHandle(g_flProc);
    g_flProc = proc;
    g_flPid = GetProcessId(proc);
    g_song[0] = 0; g_songBpm = 0;
    a[1] = (HANDLE)dlg; a[2] = proc;
    if (!DuplicateHandle(GetCurrentProcess(), proc, GetCurrentProcess(), &a[0], SYNCHRONIZE, FALSE, 0)) free(a);
    else CloseHandle(CreateThread(NULL, 0, fl_watch, a, 0, NULL));
    h[1] = (HANDLE)dlg;
    if (!DuplicateHandle(GetCurrentProcess(), proc, GetCurrentProcess(), &h[0],
                         SYNCHRONIZE | PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_DUP_HANDLE, FALSE, 0)) free(h);
    else CloseHandle(CreateThread(NULL, 0, hang_watch, h, 0, NULL));
}
static int engine_send(HWND dlg, int kind, const char *text) {
    COPYDATASTRUCT cd;
    DWORD_PTR r = 0;
    cd.dwData = (ULONG_PTR)kind; cd.cbData = text ? (DWORD)strlen(text) + 1 : 0; cd.lpData = (void *)text;
    return g_engine && SendMessageTimeoutW(g_engine, WM_COPYDATA, (WPARAM)dlg, (LPARAM)&cd, SMTO_ABORTIFHUNG, 3000, &r) != 0;
}
// A Pulp FL that already runs (this window was closed and opened again) reports here from now on.
static int adopt_engine(HWND dlg, HWND eng) {
    DWORD pid = 0;
    HANDLE p;
    if (!eng) return 0;
    GetWindowThreadProcessId(eng, &pid);
    if (!(p = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ | PROCESS_DUP_HANDLE, FALSE, pid))) return 0;
    fl_track(dlg, p);
    g_engine = eng;
    engine_send(dlg, GUI_HELLO, NULL);
    return 1;
}
static void adopt_running_fl(HWND dlg) { adopt_engine(dlg, FindWindowExW(HWND_MESSAGE, NULL, L"PulpTasks", NULL)); }

// ---- which FL (pulp.ini auto_attach=0): Join lists the running FLs instead of taking the first one ----
#define PICK_MAX 16
static DWORD g_pickPid[PICK_MAX];
static int g_pickN, g_pickSel;
static void list_measure(HWND dlg, MEASUREITEMSTRUCT *mi) {   // an owner-drawn list's row: the font's height, padded
    HDC dc = GetDC(dlg);
    HFONT of = (HFONT)SelectObject(dc, (HFONT)SendMessageW(dlg, WM_GETFONT, 0, 0));
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    SelectObject(dc, of); ReleaseDC(dlg, dc);
    mi->itemHeight = (UINT)(tm.tmHeight + tm.tmHeight / 2);
}
static INT_PTR CALLBACK pick_proc(HWND dlg, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_DRAWITEM && ((const DRAWITEMSTRUCT *)lp)->CtlType == ODT_BUTTON) { theme_button((const DRAWITEMSTRUCT *)lp); return TRUE; }
    if (m == WM_DRAWITEM && ((const DRAWITEMSTRUCT *)lp)->CtlType == ODT_LISTBOX) { theme_listitem((const DRAWITEMSTRUCT *)lp); return TRUE; }
    if (m == WM_MEASUREITEM && ((MEASUREITEMSTRUCT *)lp)->CtlType == ODT_LISTBOX) { list_measure(dlg, (MEASUREITEMSTRUCT *)lp); return TRUE; }
    if (m >= WM_CTLCOLORMSGBOX && m <= WM_CTLCOLORSTATIC) return theme_color(dlg, m, (HDC)wp, (HWND)lp);
    if (m == WM_INITDIALOG) {
        HWND w = NULL, list = GetDlgItem(dlg, IDC_P_LIST);
        theme_init(dlg);
        g_pickN = 0;
        while (g_pickN < PICK_MAX && (w = FindWindowExW(NULL, w, L"TFruityLoopsMainForm", NULL)) != NULL) {
            DWORD pid = 0;
            int k, hh = -1, mm = 0;
            wchar_t t[160], line[320];
            FILETIME c, x, kt, ut, lc;
            SYSTEMTIME st;
            HANDLE p;
            GetWindowThreadProcessId(w, &pid);
            for (k = 0; k < g_pickN && g_pickPid[k] != pid; k++) {}
            if (k < g_pickN) continue;
            if (!GetWindowTextW(w, t, 160)) wcscpy_s(t, 160, L"FL Studio");
            if ((p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) != NULL) {
                if (GetProcessTimes(p, &c, &x, &kt, &ut) && FileTimeToLocalFileTime(&c, &lc) && FileTimeToSystemTime(&lc, &st)) { hh = st.wHour; mm = st.wMinute; }
                CloseHandle(p);
            }
            if (hh >= 0) swprintf_s(line, 320, L"%s  (process %lu, started %02d:%02d)%s", t, pid, hh, mm, engine_window_of(pid) ? L"  - Pulp is in it" : L"");
            else swprintf_s(line, 320, L"%s  (process %lu)%s", t, pid, engine_window_of(pid) ? L"  - Pulp is in it" : L"");
            SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)line);
            g_pickPid[g_pickN++] = pid;
        }
        SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)L"Open a new FL Studio");
        SendMessageW(list, LB_SETCURSEL, 0, 0);
        return TRUE;
    }
    if (m == WM_COMMAND) {
        int id = LOWORD(wp);
        if (id == IDC_P_LIST && HIWORD(wp) == LBN_DBLCLK) id = IDOK;
        if (id == IDOK) { g_pickSel = (int)SendDlgItemMessageW(dlg, IDC_P_LIST, LB_GETCURSEL, 0, 0); EndDialog(dlg, IDOK); return TRUE; }
        if (id == IDCANCEL) { EndDialog(dlg, IDCANCEL); return TRUE; }
    }
    return FALSE;
}
// The FL process to use: its id, 0 = open a new FL, -1 = cancelled.
static long pick_fl(HWND dlg) {
    if (DialogBoxW(g_inst, MAKEINTRESOURCEW(IDD_PICKFL), dlg, pick_proc) != IDOK || g_pickSel < 0) return -1;
    return g_pickSel < g_pickN ? (long)g_pickPid[g_pickSel] : 0;
}
static void session_buttons(HWND dlg) {
    int on = g_netState == NET_ON || g_netState == NET_CONNECTING, fl = fl_running();
    SetDlgItemTextW(dlg, IDC_J_JOIN, !fl ? L"Join" : on ? L"Disconnect" : L"Connect");
    EnableWindow(GetDlgItem(dlg, IDC_M_OPENFL), !fl);
    EnableWindow(GetDlgItem(dlg, IDC_S_RESYNC), fl && g_netState == NET_ON);
}

static void wide_to_utf8(const wchar_t *w, char *out, int cap) {
    if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, out, cap, NULL, NULL)) out[0] = 0;
}

// ---------------- the room browser (a dedicated server's GET /rooms) ----------------
// Pulp's built-in host has no list (it answers 404): it holds one session, which plain Join reaches.
#define ROOMS_MAX      256
#define ROOMS_BODY_MAX (64 * 1024)
#define ROOM_NAME_MAX  32
#define WM_ROOMS_DONE  (WM_APP + 60)
typedef struct { wchar_t name[ROOM_NAME_MAX + 8]; int people, max, locked; } RoomRow;
typedef struct { HWND dlg; char url[1600]; char pw[800]; int code; char *body; } RoomsReq;   // code 0: no answer, -1: bad address
static RoomRow g_rooms[ROOMS_MAX];
static int g_roomsN, g_roomsKnown;                    // known: the server answered with its list
static const wchar_t *g_roomsUrl, *g_roomsPw;         // the address and password in Pulp's window

static DWORD WINAPI rooms_thread(LPVOID p) {
    RoomsReq *r = (RoomsReq *)p;
    NetUrl u;
    HINTERNET ses = NULL, con = NULL, req = NULL;
    char enc[2400];
    wchar_t hdr[2500];
    int o = 0, i;
    r->body = (char *)calloc(1, ROOMS_BODY_MAX + 1);
    for (i = 0; r->pw[i] && o < (int)sizeof(enc) - 4; i++) {   // percent-encoded: headers aren't UTF-8
        unsigned char c = (unsigned char)r->pw[i];
        if (isalnum(c)) enc[o++] = (char)c;
        else o += sprintf_s(enc + o, sizeof(enc) - o, "%%%02X", c);
    }
    enc[o] = 0;
    if (!parse_url(r->url, &u)) r->code = -1;
    else if ((ses = WinHttpOpen(L"Pulp", WINHTTP_ACCESS_TYPE_NO_PROXY, NULL, NULL, 0)) != NULL) {
        WinHttpSetTimeouts(ses, 5000, 5000, 15000, 15000);    // (a server that scales to zero wakes up first)
        if ((con = WinHttpConnect(ses, u.host, u.port, 0)) != NULL &&
            (req = WinHttpOpenRequest(con, L"GET", L"/rooms", NULL, NULL, NULL, u.secure ? WINHTTP_FLAG_SECURE : 0)) != NULL) {
            DWORD code = 0, sz = sizeof(code), got = 0, n = 0;
            swprintf_s(hdr, 2500, L"x-pulp-password: %S", enc);
            WinHttpAddRequestHeaders(req, hdr, (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
            if (WinHttpSendRequest(req, NULL, 0, NULL, 0, 0, 0) && WinHttpReceiveResponse(req, NULL) &&
                WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &sz, NULL)) {
                r->code = (int)code;
                while (r->body && n < ROOMS_BODY_MAX && WinHttpReadData(req, r->body + n, ROOMS_BODY_MAX - n, &got) && got) n += got;
            }
        }
        if (req) WinHttpCloseHandle(req);
        if (con) WinHttpCloseHandle(con);
        WinHttpCloseHandle(ses);
    }
    SecureZeroMemory(enc, sizeof(enc)); SecureZeroMemory(hdr, sizeof(hdr)); SecureZeroMemory(r->pw, sizeof(r->pw));
    if (!PostMessageW(r->dlg, WM_ROOMS_DONE, 0, (LPARAM)r)) { free(r->body); free(r); }   // (the dialog was closed)
    return 0;
}
static void rooms_fetch(HWND dlg) {
    RoomsReq *r = (RoomsReq *)calloc(1, sizeof(RoomsReq));
    HANDLE th;
    r->dlg = dlg;
    wide_to_utf8(g_roomsUrl, r->url, sizeof(r->url));
    wide_to_utf8(g_roomsPw, r->pw, sizeof(r->pw));
    EnableWindow(GetDlgItem(dlg, IDC_R_REFRESH), FALSE);
    if ((th = CreateThread(NULL, 0, rooms_thread, r, 0, NULL)) != NULL) CloseHandle(th);
    else { free(r); EnableWindow(GetDlgItem(dlg, IDC_R_REFRESH), TRUE); }
}
static const RoomRow *room_find(const wchar_t *name) {
    int i;
    for (i = 0; i < g_roomsN; i++) if (_wcsicmp(g_rooms[i].name, name) == 0) return &g_rooms[i];
    return NULL;
}
static void rooms_buttons(HWND dlg) {                  // Join a room that's there, Create one that isn't
    wchar_t name[64];
    GetDlgItemTextW(dlg, IDC_R_NAME, name, 64);
    SetDlgItemTextW(dlg, IDOK, room_find(name) ? L"Join" : L"Create room");
    EnableWindow(GetDlgItem(dlg, IDOK), g_roomsKnown && name[0]);
    EnableWindow(GetDlgItem(dlg, IDC_R_MERGE), g_roomsKnown && !room_find(name));   // (the room's own choice, once it exists)
}
static void rooms_show(HWND dlg, RoomsReq *r) {
    HWND list = GetDlgItem(dlg, IDC_R_LIST);
    char *line, *next = NULL;
    int i;
    g_roomsN = 0;
    g_roomsKnown = r->code == 200 && r->body && strncmp(r->body, "pulp-rooms 1\n", 13) == 0;
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    if (g_roomsKnown) {
        for (line = strtok_s(r->body + 13, "\n", &next); line && g_roomsN < ROOMS_MAX; line = strtok_s(NULL, "\n", &next)) {
            char nm[ROOM_NAME_MAX + 8];
            RoomRow *w = &g_rooms[g_roomsN];
            if (sscanf_s(line, "%39[^\t]\t%d\t%d\t%d", nm, (unsigned)sizeof(nm), &w->people, &w->max, &w->locked) != 4) continue;
            MultiByteToWideChar(CP_UTF8, 0, nm, -1, w->name, ROOM_NAME_MAX + 8);
            g_roomsN++;
        }
        for (i = 0; i < g_roomsN; i++) {
            wchar_t row[120];
            swprintf_s(row, 120, L"%s  -  %d / %d people%s", g_rooms[i].name, g_rooms[i].people, g_rooms[i].max, g_rooms[i].locked ? L"  -  password" : L"");
            SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)row);
        }
    }
    SetDlgItemTextW(dlg, IDC_R_INFO,
        g_roomsKnown ? (g_roomsN ? L"Pick a room to join, or type a new name to create one." : L"No rooms yet: type a name to create one.") :
        r->code == 401 ? L"Wrong server password: close this, enter it next to the address in Pulp's window, and try again." :
        r->code == 429 ? L"Too many wrong passwords from your address: try again in a few minutes." :
        r->code == -1 ? L"That server address isn't valid." :
        r->code == 0 ? L"Can't reach that server: check the address, and that the server is running." :
        L"This server has no rooms (a session hosted with Pulp has just one, or it's an older pulp-server). Close this and click Join.");
    EnableWindow(GetDlgItem(dlg, IDC_R_REFRESH), TRUE);
    rooms_buttons(dlg);
}
static int rooms_ok(HWND dlg) {
    wchar_t name[64], pw[256];
    const RoomRow *row;
    int i;
    GetDlgItemTextW(dlg, IDC_R_NAME, name, 64);
    GetDlgItemTextW(dlg, IDC_R_PW, pw, 256);
    for (i = 0; name[i]; i++) {
        if (!((name[i] < 128 && isalnum(name[i])) || name[i] == L'-' || name[i] == L'_')) i = -1;
        if (i < 0) break;
        name[i] = towupper(name[i]);
    }
    if (i < 1 || i > ROOM_NAME_MAX) {
        fail_box(dlg, L"A room name is 1 to %d letters, digits, - or _.", ROOM_NAME_MAX);
        return 0;
    }
    row = room_find(name);
    if (row && row->locked && !pw[0]) {
        fail_box(dlg, L"Room %s has a password: enter it to join.", row->name);
        SetFocus(GetDlgItem(dlg, IDC_R_PW));
        return 0;
    }
    wcscpy_s(g_joinRoom, 40, name);
    wcscpy_s(g_joinRoomPw, 256, !row || row->locked ? pw : L"");
    g_joinMerge = !row && IsDlgButtonChecked(dlg, IDC_R_MERGE) == BST_CHECKED;
    SecureZeroMemory(pw, sizeof(pw));
    return 1;
}
static INT_PTR CALLBACK rooms_proc(HWND dlg, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_DRAWITEM && ((const DRAWITEMSTRUCT *)lp)->CtlType == ODT_BUTTON) { theme_button((const DRAWITEMSTRUCT *)lp); return TRUE; }
    if (m == WM_DRAWITEM && ((const DRAWITEMSTRUCT *)lp)->CtlType == ODT_LISTBOX) { theme_listitem((const DRAWITEMSTRUCT *)lp); return TRUE; }
    if (m == WM_MEASUREITEM && ((MEASUREITEMSTRUCT *)lp)->CtlType == ODT_LISTBOX) { list_measure(dlg, (MEASUREITEMSTRUCT *)lp); return TRUE; }
    if (m >= WM_CTLCOLORMSGBOX && m <= WM_CTLCOLORSTATIC) return theme_color(dlg, m, (HDC)wp, (HWND)lp);
    if (m == WM_NOTIFY) {
        LRESULT r = theme_check((const NMCUSTOMDRAW *)lp);
        if (r == -1) return FALSE;
        SetWindowLongPtrW(dlg, DWLP_MSGRESULT, r);
        return TRUE;
    }
    if (m == WM_INITDIALOG) {
        theme_init(dlg);
        g_roomsN = g_roomsKnown = 0;
        rooms_buttons(dlg);
        rooms_fetch(dlg);
        return TRUE;
    }
    if (m == WM_ROOMS_DONE) {
        RoomsReq *r = (RoomsReq *)lp;
        rooms_show(dlg, r);
        free(r->body);
        free(r);
        return TRUE;
    }
    if (m == WM_COMMAND) {
        int id = LOWORD(wp);
        if (id == IDC_R_LIST && (HIWORD(wp) == LBN_SELCHANGE || HIWORD(wp) == LBN_DBLCLK)) {
            int sel = (int)SendDlgItemMessageW(dlg, IDC_R_LIST, LB_GETCURSEL, 0, 0);
            if (sel >= 0 && sel < g_roomsN) SetDlgItemTextW(dlg, IDC_R_NAME, g_rooms[sel].name);
            if (HIWORD(wp) == LBN_DBLCLK && sel >= 0 && !(sel < g_roomsN && g_rooms[sel].locked)) id = IDOK;
        }
        if (id == IDC_R_NAME && HIWORD(wp) == EN_CHANGE) rooms_buttons(dlg);
        if (id == IDC_R_REFRESH) rooms_fetch(dlg);
        if (id == IDOK && g_roomsKnown && rooms_ok(dlg)) { EndDialog(dlg, IDOK); return TRUE; }
        if (id == IDCANCEL) { EndDialog(dlg, IDCANCEL); return TRUE; }
    }
    return FALSE;
}
static void secret_get_w(const wchar_t *key, wchar_t *out, int cap) {
    char u[512];
    pulpcfg_get_secret(key, u, sizeof(u));
    MultiByteToWideChar(CP_UTF8, 0, u, -1, out, cap);
    SecureZeroMemory(u, sizeof(u));
}
static void secret_set_w(const wchar_t *key, const wchar_t *w) {
    char u[512];
    wide_to_utf8(w, u, sizeof(u));
    pulpcfg_set_secret(key, u[0] ? u : NULL);
    SecureZeroMemory(u, sizeof(u));
}
static void main_flinfo(HWND dlg) {
    wchar_t dir[MAX_PATH * 2], why[256], ver[64], line[MAX_PATH * 2 + 80];
    pulpcfg_get(L"fl_dir", dir, MAX_PATH * 2);
    if (check_fl_dir(dir, why, 256, ver, 64)) swprintf_s(line, MAX_PATH * 2 + 80, L"FL Studio %s  \x00B7  %s", ver, dir);
    else swprintf_s(line, MAX_PATH * 2 + 80, L"\x2716 %s", why);
    SetDlgItemTextW(dlg, IDC_M_FLINFO, line);
}
// The song name box -> pulp.ini (empty = none). An FL that leads a session with an untitled
// project saves it under this name (the engine's leader_name_project).
static void main_save_song(HWND dlg) {
    wchar_t s[128];
    size_t n;
    GetDlgItemTextW(dlg, IDC_M_SONG, s, 128);
    for (n = wcslen(s); n && (s[n - 1] == L' ' || s[n - 1] == L'.'); ) s[--n] = 0;
    pulpcfg_set(L"song_name", s[0] && s[0] != L' ' ? s : NULL);
}
// The name box -> pulp.ini. 0 (and a message) if it has nothing usable.
static int main_save_name(HWND dlg) {
    wchar_t raw[128], name[PULP_NAME_MAX + 1];
    GetDlgItemTextW(dlg, IDC_M_NAME, raw, 128);
    if (!pulp_sanitize_name(raw, name, PULP_NAME_MAX + 1)) {
        fail_box(dlg, L"Enter a name with at least one letter or digit.");
        SetFocus(GetDlgItem(dlg, IDC_M_NAME));
        return 0;
    }
    pulpcfg_set(L"name", name);
    SetDlgItemTextW(dlg, IDC_M_NAME, name);
    return 1;
}
static int main_launch(HWND dlg, const wchar_t *url, const wchar_t *pw) {
    wchar_t dir[MAX_PATH * 2], why[256], ver[64];
    HANDLE p;
    pulpcfg_get(L"fl_dir", dir, MAX_PATH * 2);
    if (!check_fl_dir(dir, why, 256, ver, 64)) { fail_box(dlg, L"%s\n\nPick your FL Studio folder: Settings..., \"FL folder...\".", why); return 0; }
    if (!(p = launch(dir, url, pw, dlg))) return 0;
    fl_track(dlg, p);
    g_engine = NULL;
    g_netState = NET_OFF;
    SetDlgItemTextW(dlg, IDC_S_STATUS, L"FL is starting...");
    session_buttons(dlg);
    return 1;
}
// One log for FL's events and the host's, newest at the bottom: a read-only text box, so any of it can
// be selected and copied (Ctrl+C, right-click > Copy, Ctrl+A for all). A new line doesn't move a view
// scrolled up to read, nor a selection. The oldest quarter goes once it holds LOG_KEEP_CHARS.
#define LOG_KEEP_CHARS 500000
static void main_log(HWND dlg, const wchar_t *line) {
    HWND ed = GetDlgItem(dlg, IDC_S_LOG);
    wchar_t s[1100];
    SYSTEMTIME t;
    DWORD a = 0, b = 0;
    SCROLLINFO si;
    int len = GetWindowTextLengthW(ed), first = (int)SendMessageW(ed, EM_GETFIRSTVISIBLELINE, 0, 0), hpos = GetScrollPos(ed, SB_HORZ), follow;
    si.cbSize = sizeof(si); si.fMask = SIF_ALL;
    follow = !GetScrollInfo(ed, SB_VERT, &si) || si.nPos + (int)si.nPage > si.nMax;    // at the bottom (or not scrolling yet)
    GetLocalTime(&t);
    swprintf_s(s, 1100, L"%s%02d:%02d:%02d  %s", len ? L"\r\n" : L"", t.wHour, t.wMinute, t.wSecond, line);
    SendMessageW(ed, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
    SendMessageW(ed, WM_SETREDRAW, FALSE, 0);
    SendMessageW(ed, EM_SETSEL, len, len);
    SendMessageW(ed, EM_REPLACESEL, FALSE, (LPARAM)s);
    if (len > LOG_KEEP_CHARS) {
        int cut = (int)SendMessageW(ed, EM_LINEINDEX, SendMessageW(ed, EM_GETLINECOUNT, 0, 0) / 4, 0);
        int lines = (int)SendMessageW(ed, EM_LINEFROMCHAR, cut, 0);
        SendMessageW(ed, EM_SETSEL, 0, cut);
        SendMessageW(ed, EM_REPLACESEL, FALSE, (LPARAM)L"");
        a = a > (DWORD)cut ? a - cut : 0;
        b = b > (DWORD)cut ? b - cut : 0;
        first = first > lines ? first - lines : 0;
    }
    SendMessageW(ed, EM_SETSEL, a, b);
    if (follow) SendMessageW(ed, WM_VSCROLL, SB_BOTTOM, 0);
    else SendMessageW(ed, EM_LINESCROLL, 0, first - (int)SendMessageW(ed, EM_GETFIRSTVISIBLELINE, 0, 0));
    SendMessageW(ed, WM_HSCROLL, MAKEWPARAM(SB_THUMBPOSITION, hpos), 0);
    SendMessageW(ed, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(ed, NULL, TRUE);
}
static void crash_dir(wchar_t *out, int cap) { pulpcfg_pulp_dir(out, cap); wcscat_s(out, cap, L"\\Crash reports"); }
static void open_folder(const wchar_t *d) {
    SHCreateDirectoryExW(NULL, d, NULL);
    ShellExecuteW(NULL, L"open", d, NULL, NULL, SW_SHOWNORMAL);
}

// ---- "Clear cache...": what Pulp can make again (GUIDE.md "Where Pulp keeps things") ----
// The plugin sample links (Documents\Pulp\samples), the built-in host's sample store and the engines'
// scratch files (%TEMP%\Pulp). Never songs, backups, the shared folder or settings.
static void cache_dirs(wchar_t d[3][MAX_PATH]) {
    wchar_t *la = NULL;
    pulpcfg_pulp_dir(d[0], MAX_PATH); wcscat_s(d[0], MAX_PATH, L"\\samples");
    d[1][0] = 0;
    if (SUCCEEDED(SHGetKnownFolderPath(&FOLDERID_LocalAppData, 0, NULL, &la))) swprintf_s(d[1], MAX_PATH, L"%s\\Pulp\\host-samples", la);
    CoTaskMemFree(la);
    GetTempPathW(MAX_PATH, d[2]); wcscat_s(d[2], MAX_PATH, L"Pulp");
}
// Bytes under dir; with del, its contents are deleted too (dir itself stays). Files in use are left.
static unsigned long long tree_walk(const wchar_t *dir, int del) {
    wchar_t pat[MAX_PATH], p[MAX_PATH];
    WIN32_FIND_DATAW f;
    HANDLE h;
    unsigned long long n = 0;
    swprintf_s(pat, MAX_PATH, L"%s\\*", dir);
    if ((h = FindFirstFileW(pat, &f)) == INVALID_HANDLE_VALUE) return 0;
    do {
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
        swprintf_s(p, MAX_PATH, L"%s\\%s", dir, f.cFileName);
        if (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) { if (del) RemoveDirectoryW(p); continue; }   // (never follow a link)
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { n += tree_walk(p, del); if (del) RemoveDirectoryW(p); }
        else {
            n += ((unsigned long long)f.nFileSizeHigh << 32) | f.nFileSizeLow;
            if (del) { SetFileAttributesW(p, FILE_ATTRIBUTE_NORMAL); DeleteFileW(p); }
        }
    } while (FindNextFileW(h, &f));
    FindClose(h);
    return n;
}
static void clear_cache(HWND dlg) {
    wchar_t d[3][MAX_PATH], msg[256];
    unsigned long long n = 0, left = 0;
    int i;
    if (FindWindowExW(NULL, NULL, L"TFruityLoopsMainForm", NULL) || host_running()) {
        fail_box(dlg, L"Close FL Studio%s first: a session may still be using the cache.", host_running() ? L" and stop hosting" : L"");
        return;
    }
    cache_dirs(d);
    for (i = 0; i < 3; i++) if (d[i][0]) n += tree_walk(d[i], 0);
    if (!n) { main_log(dlg, L"Clear cache: the cache is already empty."); return; }
    swprintf_s(msg, 256, L"Delete Pulp's cache (%.1f MB)?\n\npulp makes it again when it needs it. Your songs, backups, the shared "
                         L"folder and your settings aren't touched.", n / 1048576.0);
    if (MessageBoxW(dlg, msg, L"Clear cache", MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) != IDOK) return;
    for (i = 0; i < 3; i++) if (d[i][0]) { tree_walk(d[i], 1); left += tree_walk(d[i], 0); }
    swprintf_s(msg, 256, L"Clear cache: freed %.1f MB%s.", (n - left) / 1048576.0, left ? L" (some files were in use and stay)" : L"");
    main_log(dlg, msg);
}
// "Change...": another projects folder (song folders made from now on go there; old ones stay).
static void pick_projects_dir(HWND dlg) {
    IFileOpenDialog *fd = NULL;
    IShellItem *it = NULL, *cur = NULL;
    wchar_t *path = NULL, now[MAX_PATH * 2], msg[MAX_PATH * 2 + 120];
    if (FAILED(CoCreateInstance(&CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, &IID_IFileOpenDialog, (void **)&fd))) return;
    pulpcfg_projects_dir(now, MAX_PATH * 2);
    SHCreateDirectoryExW(NULL, now, NULL);
    fd->lpVtbl->SetOptions(fd, FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
    fd->lpVtbl->SetTitle(fd, L"Where should Pulp keep your songs? (one folder per song goes in here)");
    if (SUCCEEDED(SHCreateItemFromParsingName(now, NULL, &IID_IShellItem, (void **)&cur))) { fd->lpVtbl->SetFolder(fd, cur); cur->lpVtbl->Release(cur); }
    if (SUCCEEDED(fd->lpVtbl->Show(fd, dlg)) && SUCCEEDED(fd->lpVtbl->GetResult(fd, &it))) {
        if (SUCCEEDED(it->lpVtbl->GetDisplayName(it, SIGDN_FILESYSPATH, &path))) {
            pulpcfg_set(L"projects_dir", path);
            swprintf_s(msg, MAX_PATH * 2 + 120, L"Projects folder: %s (each song gets its own folder in it)", path);
            main_log(dlg, msg);
            CoTaskMemFree(path);
        }
        it->lpVtbl->Release(it);
    }
    fd->lpVtbl->Release(fd);
}

// ---- crash reports ----
// When our FL ends in a crash (an exception exit code, FL's own crash log, or Pulp's dump of a jump
// into unloaded code) everything that helps goes into Documents\Pulp\crash reports\FL crash
// <date time>.zip: FL's crash logs and its startup log from that run (FL's user data folder,
// Support\Logs), Pulp's log lines for that FL (its MODULE lines: the plugins' versions) and Pulp's dumps.
typedef struct { wchar_t *src[64], *name[64]; int n; } FileList;
static void list_add(FileList *L, const wchar_t *src, const wchar_t *name) {
    if (L->n < 64) { L->src[L->n] = _wcsdup(src); L->name[L->n] = name ? _wcsdup(name) : NULL; L->n++; }
}
// Files in dir newer than t (newest only: just the newest one).
static void add_newer(FileList *L, const wchar_t *dir, const FILETIME *t, int newest) {
    wchar_t pat[MAX_PATH * 2], best[MAX_PATH * 2] = L"";
    WIN32_FIND_DATAW fd;
    FILETIME bt = *t;
    HANDLE h;
    swprintf_s(pat, MAX_PATH * 2, L"%s\\*", dir);
    if ((h = FindFirstFileW(pat, &fd)) == INVALID_HANDLE_VALUE) return;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || CompareFileTime(&fd.ftLastWriteTime, newest ? &bt : t) <= 0) continue;
        swprintf_s(pat, MAX_PATH * 2, L"%s\\%s", dir, fd.cFileName);
        if (newest) { wcscpy_s(best, MAX_PATH * 2, pat); bt = fd.ftLastWriteTime; }
        else list_add(L, pat, NULL);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (newest && best[0]) list_add(L, best, NULL);
}
// Pulp's lines for one FL (the log is shared by every FL) -> a file of their own.
static int engine_log_of(DWORD pid, DWORD code, const wchar_t *out) {
    wchar_t tmp[MAX_PATH], src[MAX_PATH];
    FILE *in = NULL, *o = NULL;
    char line[8192], tag[32];
    GetTempPathW(MAX_PATH, tmp);
    swprintf_s(src, MAX_PATH, L"%spulp_engine.log", tmp);
    sprintf_s(tag, sizeof(tag), "[%lu]", pid);
    if (_wfopen_s(&in, src, L"rb") != 0 || !in) return 0;
    if (_wfopen_s(&o, out, L"wb") != 0 || !o) { fclose(in); return 0; }
    if (code) fprintf(o, "FL (pid %lu) exit code 0x%08lX\r\n", pid, code);
    while (fgets(line, sizeof(line), in)) if (strstr(line, tag)) fputs(line, o);
    fclose(o);
    fclose(in);
    return 1;
}

// ---- hang reports ----
// FL "not responding" for HANG_REPORT_S: a small dump of it (every thread's stack and what it points
// at, so a deadlock can be read) and Pulp's log go into Documents\Pulp\Crash reports\FL hang
// <date time>.zip. Once per hang; FL may well come back. The dump stays in %TEMP% until FL exits: if it
// is closed while not responding, it goes into that report too (people close it long before 20 s).
#define HANG_REPORT_S 8
static DWORD WINAPI hang_watch(LPVOID p) {
    HANDLE *a = (HANDLE *)p;                  // { process (ours to close), window }
    HANDLE proc = a[0];
    HWND dlg = (HWND)a[1];
    DWORD pid = GetProcessId(proc);
    int hungFor = 0, reported = 0;
    free(a);
    while (WaitForSingleObject(proc, 2000) == WAIT_TIMEOUT) {
        HWND w = NULL;
        while ((w = FindWindowExW(NULL, w, L"TFruityLoopsMainForm", NULL)) != NULL) {
            DWORD wp = 0;
            GetWindowThreadProcessId(w, &wp);
            if (wp == pid) break;
        }
        {   // answers a no-op message within 3 s? (IsHungAppWindow doesn't notice a stuck FL)
            DWORD_PTR r;
            DWORD t0 = GetTickCount();
            if (!w || SendMessageTimeoutW(w, WM_NULL, 0, 0, SMTO_BLOCK | SMTO_ABORTIFHUNG, 3000, &r)) { hungFor = 0; reported = 0; continue; }
            hungFor += 2 + (int)((GetTickCount() - t0) / 1000);
        }
        if (hungFor >= HANG_REPORT_S && !reported) {
            wchar_t dir[MAX_PATH * 2], dmp[MAX_PATH * 2], log[MAX_PATH], zip[MAX_PATH * 2], tmp[MAX_PATH];
            const wchar_t *src[2], *names[2] = { L"FL64.dmp", L"pulp_engine.log" };
            SYSTEMTIME t;
            HANDLE f;
            int n = 0;
            reported = 1;
            GetTempPathW(MAX_PATH, tmp);
            swprintf_s(dmp, MAX_PATH * 2, L"%spulp_hang_%lu.dmp", tmp, pid);
            swprintf_s(log, MAX_PATH, L"%spulp_hang_%lu.txt", tmp, pid);
            f = CreateFileW(dmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
            if (f != INVALID_HANDLE_VALUE) {
                if (MiniDumpWriteDump(proc, pid, f, (MINIDUMP_TYPE)(MiniDumpWithThreadInfo | MiniDumpWithIndirectlyReferencedMemory |
                                      MiniDumpWithUnloadedModules | MiniDumpWithHandleData), NULL, NULL, NULL)) src[n++] = dmp;
                CloseHandle(f);
            }
            if (engine_log_of(pid, 0, log)) { if (!n) names[0] = names[1]; src[n++] = log; }
            crash_dir(dir, MAX_PATH * 2);
            SHCreateDirectoryExW(NULL, dir, NULL);
            GetLocalTime(&t);
            swprintf_s(zip, MAX_PATH * 2, L"%s\\FL hang %04d-%02d-%02d %02d%02d%02d.zip", dir, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
            if (n && pulp_zip(zip, n, src, names) > 0) {
                wchar_t *msg = (wchar_t *)malloc(sizeof(wchar_t) * (MAX_PATH * 2 + 200));
                swprintf_s(msg, MAX_PATH * 2 + 200, L"FL has not responded for %d s. Saved a hang report: %s (Settings..., \"Crash reports\" opens the folder)", hungFor, zip);
                PostMessageW(dlg, WM_HOST_LOG, 0, (LPARAM)msg);      // the log, as the host's lines are
            }
            DeleteFileW(log);                         // (the dump: crash_collect)
        }
    }
    CloseHandle(proc);
    return 0;
}

// ---- the dump of a crash ----
// Something in our FL faulted and its engine asks for a dump while that thread waits (engine: fault_report; at: its
// EXCEPTION_POINTERS, in FL): %TEMP%\pulp_fault_<pid>_<address>.dmp. Kept only if FL ends over it (fault_pick).
static int fault_dump(DWORD pid, DWORD tid, EXCEPTION_POINTERS *at) {
    MINIDUMP_EXCEPTION_INFORMATION mx;
    EXCEPTION_POINTERS ep;
    EXCEPTION_RECORD er;
    wchar_t path[MAX_PATH], tmp[MAX_PATH];
    HANDLE f;
    int ok;
    if (!g_flProc || pid != g_flPid || !ReadProcessMemory(g_flProc, at, &ep, sizeof(ep), NULL) ||
        !ReadProcessMemory(g_flProc, ep.ExceptionRecord, &er, sizeof(er), NULL)) return 0;
    GetTempPathW(MAX_PATH, tmp);
    swprintf_s(path, MAX_PATH, L"%spulp_fault_%lu_%016llX.dmp", tmp, pid, (unsigned long long)er.ExceptionAddress);
    f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    mx.ThreadId = tid; mx.ExceptionPointers = at; mx.ClientPointers = TRUE;
    ok = MiniDumpWriteDump(g_flProc, pid, f, (MINIDUMP_TYPE)(MiniDumpWithThreadInfo | MiniDumpWithIndirectlyReferencedMemory |
                           MiniDumpWithUnloadedModules), &mx, NULL, NULL);
    CloseHandle(f);
    if (!ok) DeleteFileW(path);
    return ok;
}
// Of pid's fault dumps the one FL's crash logs (in L) name the address of, else the newest -> best ("": none). The others
// were handled by whoever caused them: deleted.
static void fault_pick(const FileList *L, DWORD pid, wchar_t *best) {
    wchar_t pat[MAX_PATH], path[MAX_PATH], tmp[MAX_PATH];
    WIN32_FIND_DATAW fd;
    FILETIME bt = { 0 };
    HANDLE h;
    int named = 0;
    best[0] = 0;
    GetTempPathW(MAX_PATH, tmp);
    swprintf_s(pat, MAX_PATH, L"%spulp_fault_%lu_*.dmp", tmp, pid);
    if ((h = FindFirstFileW(pat, &fd)) == INVALID_HANDLE_VALUE) return;
    do {
        static char txt[1 << 16];
        char at[32];
        int i, hit = 0;
        swprintf_s(path, MAX_PATH, L"%s%s", tmp, fd.cFileName);
        sprintf_s(at, sizeof(at), "%.16S", wcsrchr(fd.cFileName, L'_') + 1);
        for (i = 0; L && i < L->n && !hit; i++) {
            FILE *f = NULL;
            size_t n;
            if (_wfopen_s(&f, L->src[i], L"rb") != 0 || !f) continue;
            n = fread(txt, 1, sizeof(txt) - 1, f); txt[n] = 0;
            fclose(f);
            hit = strstr(txt, at) != NULL;
        }
        if (L && (hit > named || (hit == named && CompareFileTime(&fd.ftLastWriteTime, &bt) > 0))) {
            if (best[0]) DeleteFileW(best);
            wcscpy_s(best, MAX_PATH, path); bt = fd.ftLastWriteTime; named = hit;
        } else DeleteFileW(path);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static void crash_collect(HWND dlg, HANDLE proc) {
    FILETIME start, e, k, u;
    DWORD code = 0, pid = GetProcessId(proc), sz = sizeof(wchar_t) * MAX_PATH;
    wchar_t ud[MAX_PATH], dir[MAX_PATH * 2], tmp[MAX_PATH], log[MAX_PATH], zip[MAX_PATH * 2], msg[MAX_PATH * 3];
    wchar_t hang[MAX_PATH], fault[MAX_PATH];
    FileList L;
    SYSTEMTIME t;
    int i, n, crashed, closedHung;
    memset(&L, 0, sizeof(L));
    GetTempPathW(MAX_PATH, tmp);
    swprintf_s(hang, MAX_PATH, L"%spulp_hang_%lu.dmp", tmp, GetProcessId(proc));
    if (!GetExitCodeProcess(proc, &code) || !GetProcessTimes(proc, &start, &e, &k, &u)) { DeleteFileW(hang); fault_pick(NULL, pid, fault); return; }
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Image-Line\\Shared\\Paths", L"Shared data", RRF_RT_REG_SZ, NULL, ud, &sz) != ERROR_SUCCESS) {
        SHGetFolderPathW(NULL, CSIDL_PERSONAL, NULL, 0, ud);
        wcscat_s(ud, MAX_PATH, L"\\Image-Line");
    }
    if (ud[0] && ud[wcslen(ud) - 1] == L'\\') ud[wcslen(ud) - 1] = 0;
    swprintf_s(dir, MAX_PATH * 2, L"%s\\FL Studio\\Support\\Logs\\Crash", ud);
    add_newer(&L, dir, &start, 0);
    GetTempPathW(MAX_PATH, tmp);
    swprintf_s(dir, MAX_PATH * 2, L"%spulp_crash_%lu.dmp", tmp, pid);
    {   // an empty one: the fault came while FL was quitting and nothing got written (no crash of its own then)
        WIN32_FILE_ATTRIBUTE_DATA fa;
        if (GetFileAttributesExW(dir, GetFileExInfoStandard, &fa)) {
            if (fa.nFileSizeLow || fa.nFileSizeHigh) list_add(&L, dir, NULL);
            else DeleteFileW(dir);
        }
    }
    // 0xCFFFFFFF: Windows closed FL while it wasn't responding ("Close the program"); Task Manager gives 1
    closedHung = code == 0xCFFFFFFFu;
    crashed = L.n > 0 || (code >= 0xC0000000u && code < 0xD0000000u);      // an exception code
    fault_pick(crashed ? &L : NULL, pid, fault);
    if (crashed) {
        if (fault[0]) list_add(&L, fault, L"FL64 crash.dmp");
        swprintf_s(dir, MAX_PATH * 2, L"%s\\FL Studio\\Support\\Logs\\Startup", ud);
        add_newer(&L, dir, &start, 1);
        swprintf_s(log, MAX_PATH, L"%spulp_log_%lu.txt", tmp, pid);
        if (engine_log_of(pid, code, log)) list_add(&L, log, L"pulp_engine.log");
        if (GetFileAttributesW(hang) != INVALID_FILE_ATTRIBUTES) list_add(&L, hang, L"FL64 not responding.dmp");
        crash_dir(dir, MAX_PATH * 2);
        SHCreateDirectoryExW(NULL, dir, NULL);
        GetLocalTime(&t);
        swprintf_s(zip, MAX_PATH * 2, L"%s\\FL %s %04d-%02d-%02d %02d%02d%02d.zip", dir, closedHung ? L"not responding" : L"crash",
                   t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        n = pulp_zip(zip, L.n, (const wchar_t *const *)L.src, (const wchar_t *const *)L.name);
        DeleteFileW(log);
        if (n > 0) swprintf_s(msg, MAX_PATH * 3, L"%s (exit code 0x%08lX). Report: %s  (Settings..., \"Crash reports\" opens the folder: send it to whoever helps you with Pulp)",
                              closedHung ? L"FL stopped responding and was closed" : L"FL crashed", code, zip);
        else swprintf_s(msg, MAX_PATH * 3, L"%s (exit code 0x%08lX). The report could not be written.", closedHung ? L"FL stopped responding and was closed" : L"FL crashed", code);
        main_log(dlg, msg);
    }
    DeleteFileW(hang);
    if (fault[0]) DeleteFileW(fault);
    for (i = 0; i < L.n; i++) { free(L.src[i]); free(L.name[i]); }
}

// ---- Export log ----
// What helps find out what went wrong in a session, as one zip to send: Pulp's log lines of our FL (the
// end of the whole log file if there's no FL of ours to pick out), this window's log, the built-in
// host's log, and the versions and settings (never a password). Documents\Pulp\Logs\Pulp log <time>.zip.
static int file_tail(const wchar_t *src, const wchar_t *dst, long long keep) {   // the last `keep` bytes, from a line start
    FILE *in = NULL, *o = NULL;
    char buf[65536];
    size_t n;
    long long sz;
    if (_wfopen_s(&in, src, L"rb") != 0 || !in) return 0;
    _fseeki64(in, 0, SEEK_END);
    sz = _ftelli64(in);
    _fseeki64(in, sz > keep ? sz - keep : 0, SEEK_SET);
    if (sz > keep) { int c; while ((c = fgetc(in)) != EOF && c != '\n') {} }
    if (_wfopen_s(&o, dst, L"wb") != 0 || !o) { fclose(in); return 0; }
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) fwrite(buf, 1, n, o);
    fclose(o); fclose(in);
    return 1;
}
static int write_utf8(const wchar_t *path, const wchar_t *text) {
    int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, NULL, 0, NULL, NULL);
    char *u = (char *)malloc(n > 0 ? n : 1);
    FILE *o = NULL;
    if (n <= 0 || !WideCharToMultiByte(CP_UTF8, 0, text, -1, u, n, NULL, NULL) || _wfopen_s(&o, path, L"wb") != 0 || !o) { free(u); return 0; }
    fwrite("\xEF\xBB\xBF", 1, 3, o);
    fwrite(u, 1, (size_t)n - 1, o);
    fclose(o);
    free(u);
    return 1;
}
static void export_log(HWND dlg) {
    wchar_t tmp[MAX_PATH], src[MAX_PATH], eng[MAX_PATH], win[MAX_PATH], info[MAX_PATH], host[MAX_PATH], dir[MAX_PATH * 2], zip[MAX_PATH * 2];
    wchar_t msg[MAX_PATH * 3], *text, fl[600], name[128], url[600], proj[MAX_PATH * 2], prod[128] = L"", ver[64] = L"", build[32] = L"";
    FileList L;
    SYSTEMTIME t;
    DWORD sz;
    int i, n, len, on, bmin = pulpcfg_backup_min(&on);
    memset(&L, 0, sizeof(L));
    GetTempPathW(MAX_PATH, tmp);
    GetLocalTime(&t);
    swprintf_s(src, MAX_PATH, L"%spulp_engine.log", tmp);
    swprintf_s(eng, MAX_PATH, L"%spulp_export_engine.log", tmp);
    if ((g_flPid && engine_log_of(g_flPid, 0, eng)) || file_tail(src, eng, 16 << 20)) list_add(&L, eng, L"pulp_engine.log");
    len = GetWindowTextLengthW(GetDlgItem(dlg, IDC_S_LOG));
    text = (wchar_t *)malloc(((size_t)len + 1) * sizeof(wchar_t));
    GetDlgItemTextW(dlg, IDC_S_LOG, text, len + 1);
    swprintf_s(win, MAX_PATH, L"%spulp_export_window.log", tmp);
    if (write_utf8(win, text)) list_add(&L, win, L"pulp_window.log");
    free(text);
    swprintf_s(host, MAX_PATH, L"%spulp_host.log", tmp);
    if (GetFileAttributesW(host) != INVALID_FILE_ATTRIBUTES) list_add(&L, host, L"pulp_host.log");
    sz = sizeof(prod); RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"ProductName", RRF_RT_REG_SZ, NULL, prod, &sz);
    sz = sizeof(ver); RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"DisplayVersion", RRF_RT_REG_SZ, NULL, ver, &sz);
    sz = sizeof(build); RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", L"CurrentBuild", RRF_RT_REG_SZ, NULL, build, &sz);
    GetDlgItemTextW(dlg, IDC_M_FLINFO, fl, 600);
    pulpcfg_get(L"name", name, 128);
    pulpcfg_get(L"server_url", url, 600);
    pulpcfg_projects_dir(proj, MAX_PATH * 2);
    text = (wchar_t *)malloc(4096 * sizeof(wchar_t));
    swprintf_s(text, 4096,
        L"Pulp v.%s\r\n%s\r\n%s %s, build %s\r\nExported %04d-%02d-%02d %02d:%02d:%02d (this PC's time)\r\n"
        L"FL: %s (pid %lu)\r\nDetailed log: %s\r\nName: %s\r\nServer: %s\r\nProjects folder: %s\r\n"
        L"Plugin lock: %d s; project backups: %s, every %d min\r\n",
        PULP_VERSION_W, fl, prod, ver, build, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
        fl_running() ? L"running" : L"not running", g_flPid, pulpcfg_log_detailed() ? L"on" : L"off", name, url, proj,
        pulpcfg_lock_s(), on ? L"on" : L"off", bmin);
    swprintf_s(info, MAX_PATH, L"%spulp_export_info.txt", tmp);
    if (write_utf8(info, text)) list_add(&L, info, L"info.txt");
    free(text);
    pulpcfg_pulp_dir(dir, MAX_PATH * 2);
    wcscat_s(dir, MAX_PATH * 2, L"\\Logs");
    SHCreateDirectoryExW(NULL, dir, NULL);
    swprintf_s(zip, MAX_PATH * 2, L"%s\\Pulp log %04d-%02d-%02d %02d%02d%02d.zip", dir, t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    n = L.n ? pulp_zip(zip, L.n, (const wchar_t *const *)L.src, (const wchar_t *const *)L.name) : 0;
    DeleteFileW(eng); DeleteFileW(win); DeleteFileW(info);
    for (i = 0; i < L.n; i++) { free(L.src[i]); free(L.name[i]); }
    if (n <= 0) { fail_box(dlg, L"The log could not be saved."); return; }
    swprintf_s(msg, MAX_PATH * 3, L"Log exported: %s (send this file to whoever helps you with Pulp)", zip);
    main_log(dlg, msg);
    swprintf_s(msg, MAX_PATH * 3, L"/select,\"%s\"", zip);
    ShellExecuteW(NULL, L"open", L"explorer.exe", msg, NULL, SW_SHOWNORMAL);
}

// ---- people in the session: host controls ----
// Who is in the session, from the built-in host when this PC hosts (it may act on anyone), else from our FL's
// engine (GUI_PEOPLE). Make leader / sync-only / remove (and let a removed person back in) go to the host
// directly, or as the session leader through the engine to the server, which allows it only if the host does
// (Node server: always; this PC hosting: "Let the session leader use the people controls too").
#define PEOPLE_MAX 64
typedef struct { char id[72]; wchar_t name[48]; int leader, sync, banned; } Person;   // banned: 1 removed, 2 IP banned
static Person g_pl[PEOPLE_MAX], g_engPl[PEOPLE_MAX];
static int g_plN, g_engPlN, g_engCtl;
static char g_engMe[72];                  // our FL's id in the session (marks "you")
static void people_from_engine(const wchar_t *t) {   // GUI_PEOPLE (engine on_peers)
    const wchar_t *l = t;
    g_engPlN = 0; g_engCtl = _wtoi(t); g_engMe[0] = 0;
    for (; l && *l; l = wcschr(l, L'\n') ? wcschr(l, L'\n') + 1 : NULL) {
        wchar_t f[5][80] = { 0 };
        int k = 0, i = 0;
        const wchar_t *c;
        for (c = l; *c && *c != L'\n' && k < 5; c++) {
            if (*c == L'\t') { f[k][i] = 0; k++; i = 0; } else if (i < 79) f[k][i++] = *c;
        }
        if (l == t) { WideCharToMultiByte(CP_UTF8, 0, f[1], -1, g_engMe, sizeof(g_engMe), NULL, NULL); continue; }
        if ((f[0][0] != L'P' && f[0][0] != L'B') || g_engPlN >= PEOPLE_MAX) continue;
        Person *p = &g_engPl[g_engPlN++];
        WideCharToMultiByte(CP_UTF8, 0, f[1], -1, p->id, sizeof(p->id), NULL, NULL);
        wcscpy_s(p->name, 48, f[2]);
        if (f[0][0] == L'B') { p->banned = 1 + _wtoi(f[3]); p->leader = p->sync = 0; }
        else { p->banned = 0; p->leader = _wtoi(f[3]); p->sync = _wtoi(f[4]); }
    }
}
static int people_can_act(void) {         // this window may use the controls
    int i;
    if (host_running()) return 1;
    if (!g_engCtl || !fl_running() || g_netState != NET_ON) return 0;
    for (i = 0; i < g_engPlN; i++) if (g_engPl[i].leader && !strcmp(g_engPl[i].id, g_engMe)) return 1;
    return 0;
}
static Person *people_sel(HWND dlg) {
    int s = (int)SendDlgItemMessageW(dlg, IDC_PL_LIST, LB_GETCURSEL, 0, 0);
    return s >= 0 && s < g_plN ? &g_pl[s] : NULL;
}
static void people_act(HWND dlg, int ctl);
// Right-click on someone (or the menu key): make leader / sync-only / remove / ban IP, for whoever may use them.
static void people_menu(HWND dlg, LPARAM lp) {
    HWND list = GetDlgItem(dlg, IDC_PL_LIST);
    POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
    Person *p;
    HMENU m;
    int me, cmd;
    if (lp == -1) {                                   // the keyboard: at the selected row
        RECT r;
        LRESULT s = SendMessageW(list, LB_GETCURSEL, 0, 0);
        if (s < 0 || !SendMessageW(list, LB_GETITEMRECT, (WPARAM)s, (LPARAM)&r)) return;
        pt.x = r.left + 8; pt.y = r.bottom; ClientToScreen(list, &pt);
    } else {
        POINT c = pt;
        LRESULT hit;
        ScreenToClient(list, &c);
        hit = SendMessageW(list, LB_ITEMFROMPOINT, 0, MAKELPARAM(c.x, c.y));
        if (HIWORD(hit)) return;                      // (below the last row)
        SendMessageW(list, LB_SETCURSEL, LOWORD(hit), 0);
    }
    if (!(p = people_sel(dlg)) || !people_can_act()) return;
    me = g_engMe[0] && !strcmp(p->id, g_engMe) && !host_running();
    m = CreatePopupMenu();
    AppendMenuW(m, MF_STRING | (!p->banned && !p->leader ? 0 : MF_GRAYED), IDC_PL_HOST, L"Make leader...");
    AppendMenuW(m, MF_STRING | (!p->banned && !p->leader ? 0 : MF_GRAYED), IDC_PL_SYNC, p->sync ? L"Back to normal (not sync-only)" : L"Sync-only");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | (!me ? 0 : MF_GRAYED), IDC_PL_KICK, p->banned ? L"Let back in" : L"Remove...");
    AppendMenuW(m, MF_STRING | (!me && !p->banned ? 0 : MF_GRAYED), IDC_PL_BANIP, L"Ban IP...");
    cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, dlg, NULL);
    DestroyMenu(m);
    if (cmd) people_act(dlg, cmd);
}
// The Discord status (discord.h), from what this window knows now.
static void main_discord(void) {
    int i, n = 0;
    for (i = 0; i < g_plN; i++) n += !g_pl[i].banned;
    discord_show(!pulpcfg_discord() ? DC_NONE : fl_running() && g_netState == NET_ON ? DC_SESSION : host_running() ? DC_HOSTING : DC_NONE, n,
                 g_song, pulpcfg_discord_song() ? g_songBpm : 0);
}
static void main_people(HWND dlg) {
    HWND list = GetDlgItem(dlg, IDC_PL_LIST);
    Person *sel = people_sel(dlg);
    char keep[72];
    int i, at = -1;
    strcpy_s(keep, sizeof(keep), sel ? sel->id : "");
    if (host_running()) {
        HostPerson hp[PEOPLE_MAX];
        g_plN = host_people(hp, PEOPLE_MAX);
        for (i = 0; i < g_plN; i++) {
            strcpy_s(g_pl[i].id, sizeof(g_pl[i].id), hp[i].id);
            MultiByteToWideChar(CP_UTF8, 0, hp[i].name, -1, g_pl[i].name, 48);
            g_pl[i].leader = hp[i].leader; g_pl[i].sync = hp[i].sync; g_pl[i].banned = hp[i].banned;
        }
    } else {
        g_plN = fl_running() ? g_engPlN : 0;
        memcpy(g_pl, g_engPl, sizeof(Person) * g_plN);
    }
    SendMessageW(list, WM_SETREDRAW, FALSE, 0);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    for (i = 0; i < g_plN; i++) {
        wchar_t row[160];
        int me = g_engMe[0] && !strcmp(g_pl[i].id, g_engMe);
        swprintf_s(row, 160, L"%s%s%s%s%s", g_pl[i].name, me ? L"  (you)" : L"", g_pl[i].leader ? L"  \x00B7 session leader" : L"",
                   g_pl[i].sync ? L"  \x00B7 sync-only" : L"", g_pl[i].banned == 2 ? L"  \x00B7 IP banned" : g_pl[i].banned ? L"  \x00B7 removed" : L"");
        SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)row);
        if (!strcmp(g_pl[i].id, keep)) at = i;
    }
    SendMessageW(list, LB_SETCURSEL, at, 0);
    SendMessageW(list, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(list, NULL, TRUE);
    SetDlgItemTextW(dlg, IDC_PL_INFO, !g_plN ? (host_running() ? L"Nobody connected yet." : L"")
                                      : people_can_act() ? L"Right-click someone to make them leader, sync-only, or remove them."
                                      : L"Only the PC hosting the session can change who's in it.");
    main_discord();
}
static void people_act(HWND dlg, int ctl) {
    Person *p = people_sel(dlg);
    const char *action;
    wchar_t q[300];
    int on = 0;
    char err[200], cmd[200];
    if (!p || !people_can_act()) return;
    if (ctl == IDC_PL_HOST) {
        swprintf_s(q, 300, L"Make %s the session leader?\n\nTheir FL holds the project from now on, and people who join get it "
                           L"from them. Nobody has to reload.", p->name);
        if (MessageBoxW(dlg, q, L"Make leader", MB_OKCANCEL | MB_ICONQUESTION | MB_DEFBUTTON2) != IDOK) return;
        action = "give_host";
    } else if (ctl == IDC_PL_SYNC) { action = "sync_only"; on = !p->sync; }
    else if (ctl == IDC_PL_KICK && p->banned) action = "unban";
    else if (ctl == IDC_PL_BANIP) {
        swprintf_s(q, 300, L"Ban %s's IP address?\n\nThey are disconnected, and nobody from their address (or with their name) can "
                           L"join a session on this server until you let them back in (\"Let back in\" here) or it stops. "
                           L"People sharing their internet connection are shut out too.", p->name);
        if (MessageBoxW(dlg, q, L"Ban IP", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) return;
        action = "ban_ip";
    } else {
        swprintf_s(q, 300, L"Remove %s from the session?\n\nTheir FL is disconnected, and they can't join again unless you let them "
                           L"back in (\"Let back in\" here) or the session ends.", p->name);
        if (MessageBoxW(dlg, q, L"Remove", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) return;
        action = "kick";
    }
    if (host_running()) {
        if (!host_admin(action, p->id, on, err, sizeof(err))) { wchar_t w[200]; MultiByteToWideChar(CP_UTF8, 0, err, -1, w, 200); fail_box(dlg, L"%s", w); }
        main_people(dlg);
    } else {
        sprintf_s(cmd, sizeof(cmd), "%s\t%s\t%d", action, p->id, on);
        if (!engine_send(dlg, GUI_ADMIN, cmd)) fail_box(dlg, L"FL didn't answer: is it busy (a dialog open)?");
    }
}
// "Let the session leader use the people controls too": only when this PC hosts without joining (otherwise this
// window has them, and the leader is someone else's FL... or ours).
static int ini_is(const wchar_t *k, const wchar_t *v) { wchar_t t[16]; pulpcfg_get(k, t, 16); return wcscmp(t, v) == 0; }
static void leader_ctl_apply(HWND dlg) {           // (dlg: the main window, whose "Also open FL" decides)
    int also = IsDlgButtonChecked(dlg, IDC_H_ALSOFL) == BST_CHECKED;
    host_leader_controls(!also && ini_is(L"host_leaderctl", L"1"));
}
static int private_ip(const wchar_t *ip) {        // where friends outside couldn't reach (or carrier-grade NAT)
    int a = 0, b = 0;
    if (swscanf_s(ip, L"%d.%d", &a, &b) != 2) return 0;
    return a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168) || (a == 100 && b >= 64 && b <= 127) || a == 0;
}
static DWORD WINAPI upnp_thread(LPVOID p) {
    HWND dlg = (HWND)p;
    wchar_t ext[64];
    int ok = host_upnp(g_hostPort, 1, ext, 64);
    PostMessageW(dlg, WM_UPNP_DONE, ok, ok && ext[0] ? (LPARAM)_wcsdup(ext) : 0);
    return 0;
}
static void main_host_status(HWND dlg, const wchar_t *extra) {
    wchar_t s[600];
    swprintf_s(s, 600, L"Hosting on port %d.  On this network: ws://%s:%d%s%s", g_hostPort, g_lan[0] ? g_lan : L"localhost", g_hostPort,
               extra ? L"\n" : L"", extra ? extra : L"");
    SetDlgItemTextW(dlg, IDC_H_STATUS, s);
}
// "Max people": people per session on the built-in host (2..64, default 8; pulp.ini host_max_people). Applies at once,
// also while hosting (to whoever joins next).
static void max_people_apply(HWND dlg) {           // (dlg: Host options; NULL: as pulp.ini has it)
    wchar_t v[16];
    int n;
    if (dlg) GetDlgItemTextW(dlg, IDC_H_MAXPEOPLE, v, 16);
    else { pulpcfg_get(L"host_max_people", v, 16); if (!v[0]) wcscpy_s(v, 16, L"8"); }
    n = _wtoi(v);
    if (n < 2 || n > 64) {
        n = n < 2 ? (v[0] ? 2 : 8) : 64;
        swprintf_s(v, 16, L"%d", n);
        if (dlg) SetDlgItemTextW(dlg, IDC_H_MAXPEOPLE, v);
    }
    swprintf_s(v, 16, L"%d", n);
    pulpcfg_set(L"host_max_people", n == 8 ? NULL : v);
    host_set_max_people(n);
}
static void main_host_controls(HWND dlg, int on) {
    static const int ids[] = { IDC_H_PORT, IDC_H_PW, IDC_H_ALSOFL };
    int i;
    for (i = 0; i < 3; i++) EnableWindow(GetDlgItem(dlg, ids[i]), !on);
    SetDlgItemTextW(dlg, IDC_H_START, on ? L"Stop hosting" : L"Start hosting");
    if (!on) { SetDlgItemTextW(dlg, IDC_H_STATUS, L"Not hosting."); SetDlgItemTextW(dlg, IDC_H_SHARE, L""); }
    main_people(dlg);
}
static void main_host_stop(void) {
    if (!host_running()) return;
    host_stop();
    if (g_upnpOn) { host_upnp(g_hostPort, 0, NULL, 0); g_upnpOn = 0; }   // close the port again
}
static void engine_connect(HWND dlg, const wchar_t *url, const wchar_t *pw) {   // "<url>\n<password>\n<name>\n<room>\n<room password>\n<merge>"
    wchar_t name[128], w[1300];
    char m[3900];
    pulpcfg_get(L"name", name, 128);
    swprintf_s(w, 1300, L"%s\n%s\n%s\n%s\n%s\n%d", url, pw, name, g_joinRoom, g_joinRoomPw, g_joinMerge);
    wide_to_utf8(w, m, sizeof(m));
    SecureZeroMemory(w, sizeof(w));
    if (!engine_send(dlg, GUI_CONNECT, m)) fail_box(dlg, L"FL didn't answer: is it busy (a dialog open)?");
    SecureZeroMemory(m, sizeof(m));
}
// An FL we loaded the engine into late: once the engine's task window is there (it waits for FL to
// settle first), it is introduced to this window and told to connect.
#define ATTACH_TIMER  7
#define ATTACH_MAX_S  90
static wchar_t g_attachUrl[512], g_attachPw[256];
static int g_attachWait;
static void attach_tick(HWND dlg) {
    HWND e = fl_running() ? engine_window_of(g_flPid) : NULL;
    if (!e && fl_running() && ++g_attachWait < ATTACH_MAX_S * 2) return;
    KillTimer(dlg, ATTACH_TIMER);
    if (e) {
        g_engine = e;
        engine_send(dlg, GUI_HELLO, NULL);
        engine_connect(dlg, g_attachUrl, g_attachPw);
    } else if (fl_running()) main_log(dlg, L"The Pulp engine didn't start in the running FL. Close FL and Join again: Pulp then starts FL itself.");
    SecureZeroMemory(g_attachPw, sizeof(g_attachPw));
}
// Our FL connects to url: started connected, or (already running) told to connect. An FL opened
// without Pulp gets the engine first.
static void main_connect(HWND dlg, const wchar_t *url, const wchar_t *pw) {
    if (!fl_running()) {
        DWORD pid;
        HANDLE p;
        if (pulpcfg_auto_attach()) pid = plain_fl_pid();
        else {
            long r = pick_fl(dlg);
            if (r < 0) return;
            pid = (DWORD)r;
            if (pid && engine_window_of(pid)) {           // Pulp is in it already: it reports here from now on
                if (adopt_engine(dlg, engine_window_of(pid)))
                    main_log(dlg, L"Using that FL: Pulp was already in it. Click Connect if it isn't connected.");
                session_buttons(dlg);
                return;
            }
        }
        if (pid && (p = attach_engine(pid, dlg)) != NULL) {
            fl_track(dlg, p);
            g_engine = NULL;
            g_netState = NET_OFF;
            wcscpy_s(g_attachUrl, 512, url);
            wcscpy_s(g_attachPw, 256, pw);
            g_attachWait = 0;
            SetTimer(dlg, ATTACH_TIMER, 500, NULL);
            SetDlgItemTextW(dlg, IDC_S_STATUS, L"Starting Pulp in the FL that's already open...");
            main_log(dlg, L"FL was already open: loaded Pulp into it. It joins in a few seconds.");
            session_buttons(dlg);
            return;
        }
        if (pid) return;                                      // attach_engine said why
        if (main_launch(dlg, url, pw)) main_log(dlg, L"Opened FL: it joins as soon as it has started.");
        return;
    }
    if (!g_engine) { fail_box(dlg, L"FL is still starting: try again in a moment."); return; }
    engine_connect(dlg, url, pw);
}
static void main_room_clear(void) {
    g_joinUrl[0] = g_joinRoom[0] = 0;
    g_joinMerge = 0;
    SecureZeroMemory(g_joinRoomPw, sizeof(g_joinRoomPw));
}
// The Join box's address and password (saved); 0: not usable yet, and it said why.
static int main_join_fields(HWND dlg, wchar_t *url, wchar_t *pw) {
    GetDlgItemTextW(dlg, IDC_J_URL, url, 512);
    GetDlgItemTextW(dlg, IDC_J_PW, pw, 256);
    if (!url[0]) { fail_box(dlg, L"Enter the server address you got from whoever hosts."); SetFocus(GetDlgItem(dlg, IDC_J_URL)); return 0; }
    if (!main_save_name(dlg)) return 0;
    pulpcfg_set(L"server_url", url);
    if (IsDlgButtonChecked(dlg, IDC_J_REMEMBER)) secret_set_w(L"server_pw", pw); else pulpcfg_set(L"server_pw", NULL);
    return 1;
}
static void main_join(HWND dlg) {
    wchar_t url[512], pw[256];
    if (fl_running() && (g_netState == NET_ON || g_netState == NET_CONNECTING)) {
        engine_send(dlg, GUI_DISCONNECT, NULL);
        return;
    }
    if (main_join_fields(dlg, url, pw)) {
        if (wcscmp(url, g_joinUrl) != 0) main_room_clear();   // another server: its default room
        main_connect(dlg, url, pw);
    }
    SecureZeroMemory(pw, sizeof(pw));
}
static void main_rooms(HWND dlg) {
    wchar_t url[512], pw[256], line[100];
    if (main_join_fields(dlg, url, pw)) {
        g_roomsUrl = url; g_roomsPw = pw;
        if (DialogBoxW(g_inst, MAKEINTRESOURCEW(IDD_ROOMS), dlg, rooms_proc) == IDOK) {
            wcscpy_s(g_joinUrl, 512, url);
            swprintf_s(line, 100, L"Joining room %s.", g_joinRoom);
            main_log(dlg, line);
            main_connect(dlg, url, pw);
        }
    }
    SecureZeroMemory(pw, sizeof(pw));
}
static void main_host_start(HWND dlg) {
    wchar_t portS[16], pw[256], share[128];
    char pwu[512], err[200];
    int port;
    GetDlgItemTextW(dlg, IDC_H_PORT, portS, 16);
    port = _wtoi(portS);
    if (port < 1 || port > 65535) { fail_box(dlg, L"Pick a port between 1 and 65535 (8080 is fine)."); return; }
    if (!main_save_name(dlg)) return;
    GetDlgItemTextW(dlg, IDC_H_PW, pw, 256);
    if (!pw[0] && MessageBoxW(dlg, L"Host without a password? Anyone who has the address could join.", L"Pulp",
                              MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;
    wide_to_utf8(pw, pwu, sizeof(pwu));
    max_people_apply(NULL);
    host_set_notes_merge(ini_is(L"host_merge", L"1"));
    if (!host_start(port, pwu, dlg, err, sizeof(err))) {
        wchar_t w[200];
        MultiByteToWideChar(CP_UTF8, 0, err, -1, w, 200);
        SecureZeroMemory(pwu, sizeof(pwu));
        fail_box(dlg, L"Can't host: %s", w);
        return;
    }
    SecureZeroMemory(pwu, sizeof(pwu));
    g_hostPort = port;
    swprintf_s(portS, 16, L"%d", port);
    pulpcfg_set(L"host_port", portS);
    secret_set_w(L"host_pw", pw);
    pulpcfg_set(L"host_alsofl", IsDlgButtonChecked(dlg, IDC_H_ALSOFL) ? L"1" : L"0");
    leader_ctl_apply(dlg);
    host_lan_ip(g_lan, 64);
    main_host_controls(dlg, 1);
    swprintf_s(share, 128, L"ws://%s:%d", g_lan[0] ? g_lan : L"localhost", port);
    SetDlgItemTextW(dlg, IDC_H_SHARE, share);
    if (!ini_is(L"host_upnp", L"0")) {                // (Host options; on unless turned off)
        main_host_status(dlg, L"Asking your router to open the port...");
        CloseHandle(CreateThread(NULL, 0, upnp_thread, dlg, 0, NULL));
    } else main_host_status(dlg, L"For people outside your network: forward this TCP port to this PC in your router.");
    main_log(dlg, L"If Windows asks whether Pulp may use the network, allow it (private networks at least).");
    if (IsDlgButtonChecked(dlg, IDC_H_ALSOFL)) {
        swprintf_s(share, 128, L"localhost:%d", port);
        main_room_clear();
        main_connect(dlg, share, pw);
    }
    SecureZeroMemory(pw, sizeof(pw));
}
static void main_copy(HWND dlg) {
    wchar_t s[256];
    size_t n;
    HGLOBAL g;
    GetDlgItemTextW(dlg, IDC_H_SHARE, s, 256);
    if (!s[0] || !OpenClipboard(dlg)) return;
    EmptyClipboard();
    n = (wcslen(s) + 1) * sizeof(wchar_t);
    if ((g = GlobalAlloc(GMEM_MOVEABLE, n)) != NULL) {
        memcpy(GlobalLock(g), s, n);
        GlobalUnlock(g);
        SetClipboardData(CF_UNICODETEXT, g);
    }
    CloseClipboard();
}

static int wnd_is_edit(HWND h) { wchar_t c[16]; return GetClassNameW(h, c, 16) && !_wcsicmp(c, L"Edit"); }
static int wnd_is_button(HWND h) { wchar_t c[16]; return GetClassNameW(h, c, 16) && !_wcsicmp(c, L"Button"); }
// ---- the window's look: dark peel brown, cream text, the orange on the main actions ----
// The colors come from the icon (Orange.svg): the accent is its orange (between #F47C26 and #F99122), pressed
// leans to its red-orange edge (#E7442C). The accent is only on the main actions (Join, Start hosting, OK), with
// dark text on it (7.4:1; pressed 5.3:1). Text is 4.5:1+ on its background; control edges (buttons, checkboxes) 3:1+.
#define C_BG        RGB(0x1A, 0x13, 0x0E)
#define C_FIELD     RGB(0x27, 0x1C, 0x14)      // text boxes, lists, the log; white buttons' fill
#define C_TEXT      RGB(0xFB, 0xEE, 0xDF)
#define C_MUTED     RGB(0xC2, 0xA6, 0x8C)
#define C_ACCENT    RGB(0xF7, 0x86, 0x2B)      // the orange
#define C_ACCENT_DN RGB(0xE7, 0x5E, 0x24)
#define C_ONACCENT  RGB(0x1A, 0x13, 0x0E)
#define C_EDGE      RGB(0x8C, 0x70, 0x58)      // a control's outline
#define C_FRAME     RGB(0x4C, 0x38, 0x29)      // a section's frame (decoration)
#define C_PRESSED   RGB(0x35, 0x27, 0x1C)
#define C_OFF       RGB(0x2B, 0x21, 0x19)
#define C_OFFTEXT   RGB(0x7F, 0x6A, 0x58)
static HBRUSH g_brBg, g_brField;
static HFONT g_fontHead;
static void round_rect(HDC dc, const RECT *r, COLORREF fill, COLORREF edge, int rad) {
    HBRUSH b = CreateSolidBrush(fill), ob = (HBRUSH)SelectObject(dc, b);
    HPEN p = CreatePen(PS_SOLID, 1, edge), op = (HPEN)SelectObject(dc, p);
    RoundRect(dc, r->left, r->top, r->right, r->bottom, rad, rad);
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(b); DeleteObject(p);
}
// A section frame (group box), painted here: the classic one's white etched line glares on dark. Its caption sits
// on the frame's top edge; the inside is left to the controls in it.
static LRESULT CALLBACK group_proc(HWND h, UINT m, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref) {
    (void)id; (void)ref;
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT r, t;
        wchar_t s[128];
        SIZE ts;
        HFONT of = (HFONT)SelectObject(dc, g_fontHead);
        HPEN p = CreatePen(PS_SOLID, 1, C_FRAME), op = (HPEN)SelectObject(dc, p);
        HBRUSH ob = (HBRUSH)SelectObject(dc, GetStockObject(NULL_BRUSH));
        GetClientRect(h, &r);
        GetWindowTextW(h, s, 128);
        GetTextExtentPoint32W(dc, s, (int)wcslen(s), &ts);
        RoundRect(dc, r.left, r.top + ts.cy / 2, r.right, r.bottom, 8, 8);
        SetRect(&t, r.left + 6, r.top, r.left + 6 + ts.cx, r.top + ts.cy);
        FillRect(dc, &t, g_brBg);
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, C_TEXT);
        DrawTextW(dc, s, -1, &t, DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, ob); SelectObject(dc, op); SelectObject(dc, of);
        DeleteObject(p);
        EndPaint(h, &ps);
        return 0;
    }
    if (m == WM_ERASEBKGND) return 1;
    return DefSubclassProc(h, m, wp, lp);
}
// A scrolling text box / list (the log): Windows draws its border light; ours goes over it, in the dark edge color.
static LRESULT CALLBACK frame_proc(HWND h, UINT m, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref) {
    LRESULT r = DefSubclassProc(h, m, wp, lp);
    (void)id; (void)ref;
    if (m == WM_NCPAINT) {
        HDC dc = GetWindowDC(h);
        RECT w;
        HBRUSH b = CreateSolidBrush(C_FRAME);
        GetWindowRect(h, &w);
        OffsetRect(&w, -w.left, -w.top);
        FrameRect(dc, &w, b);
        InflateRect(&w, -1, -1);
        FrameRect(dc, &w, g_brField);
        DeleteObject(b);
        ReleaseDC(h, dc);
    }
    return r;
}
// Dark title bar, dark scrollbars (the log, lists), our own push buttons and section frames. Checkboxes keep their
// state and are drawn in theme_check (NM_CUSTOMDRAW): themed, their text is black whatever color is asked for.
static void theme_init(HWND dlg) {
    HWND c = NULL;
    BOOL dark = TRUE;
    if (!g_brBg) { g_brBg = CreateSolidBrush(C_BG); g_brField = CreateSolidBrush(C_FIELD); }
    if (!g_fontHead) {                                         // section captions: the dialog's font, bold
        LOGFONTW lf;
        GetObjectW((HFONT)SendMessageW(dlg, WM_GETFONT, 0, 0), sizeof(lf), &lf);
        lf.lfWeight = FW_SEMIBOLD;
        g_fontHead = CreateFontIndirectW(&lf);
    }
    DwmSetWindowAttribute(dlg, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    while ((c = FindWindowExW(dlg, c, NULL, NULL)) != NULL) {
        LONG_PTR st = GetWindowLongPtrW(c, GWL_STYLE), type = st & BS_TYPEMASK;
        if (!wnd_is_button(c)) {                               // (the light theme's text-box outline glares on dark)
            wchar_t cls[16];
            if ((st & (WS_VSCROLL | WS_HSCROLL)) || (GetClassNameW(c, cls, 16) && !_wcsicmp(cls, L"ListBox"))) {   // dark scrollbars;
                // its border repainted (frame_proc). (A short list drops WS_VSCROLL until it needs it.)
                SetWindowTheme(c, L"DarkMode_Explorer", NULL);
                SetWindowSubclass(c, frame_proc, 2, 0);
                SetWindowPos(c, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
            } else if (wnd_is_edit(c)) SetWindowTheme(c, L"DarkMode_CFD", NULL);
            continue;
        }
        if (type == BS_PUSHBUTTON || type == BS_DEFPUSHBUTTON) SetWindowLongPtrW(c, GWL_STYLE, (st & ~(LONG_PTR)BS_TYPEMASK) | BS_OWNERDRAW);
        else if (type == BS_GROUPBOX) SetWindowSubclass(c, group_proc, 1, 0);
    }
}
static void theme_button(const DRAWITEMSTRUCT *di) {
    HDC dc = di->hDC;
    RECT r = di->rcItem;
    wchar_t t[128];
    int prim = di->CtlID == IDC_J_JOIN || di->CtlID == IDC_H_START || di->CtlID == IDOK;
    int off = (di->itemState & ODS_DISABLED) != 0, down = (di->itemState & ODS_SELECTED) != 0, focus = (di->itemState & ODS_FOCUS) != 0;
    COLORREF fill = off ? C_OFF : prim ? (down ? C_ACCENT_DN : C_ACCENT) : (down ? C_PRESSED : C_FIELD);
    COLORREF ink = off ? C_OFFTEXT : prim ? C_ONACCENT : C_TEXT;
    HFONT of = (HFONT)SelectObject(dc, (HFONT)SendMessageW(di->hwndItem, WM_GETFONT, 0, 0));
    FillRect(dc, &r, g_brBg);                                  // (the corners)
    round_rect(dc, &r, fill, off ? C_OFF : prim ? fill : C_EDGE, 10);
    GetWindowTextW(di->hwndItem, t, 128);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, ink);
    DrawTextW(dc, t, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    if (focus && !(di->itemState & ODS_NOFOCUSRECT)) {         // keyboard focus (Windows hides it for mouse users)
        RECT f = r;
        InflateRect(&f, -3, -3);
        SetBkColor(dc, fill);
        DrawFocusRect(dc, &f);
    }
    SelectObject(dc, of);
}
// An owner-drawn list's row: the selected one in the accent (dark text on it), the rest on the field color.
static void theme_listitem(const DRAWITEMSTRUCT *di) {
    wchar_t s[400];
    RECT r = di->rcItem;
    int sel = (di->itemState & ODS_SELECTED) != 0;
    HBRUSH b;
    if (di->itemID == (UINT)-1) return;
    b = CreateSolidBrush(sel ? C_ACCENT : C_FIELD);
    FillRect(di->hDC, &r, b);
    DeleteObject(b);
    SendMessageW(di->hwndItem, LB_GETTEXT, di->itemID, (LPARAM)s);
    SetBkMode(di->hDC, TRANSPARENT);
    SetTextColor(di->hDC, sel ? C_ONACCENT : C_TEXT);
    r.left += 4;
    DrawTextW(di->hDC, s, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
    if (di->itemState & ODS_FOCUS) { SetBkColor(di->hDC, sel ? C_ACCENT : C_FIELD); DrawFocusRect(di->hDC, &di->rcItem); }
}
// NM_CUSTOMDRAW from a checkbox: box, tick and label in our colors (the control keeps its own checked state).
// Returns the dialog result, or -1 for anything that isn't a checkbox's prepaint.
static LRESULT theme_check(const NMCUSTOMDRAW *cd) {
    HWND h = cd->hdr.hwndFrom;
    LONG_PTR type = GetWindowLongPtrW(h, GWL_STYLE) & BS_TYPEMASK;
    HDC dc = cd->hdc;
    RECT r = cd->rc, box, txt;
    wchar_t s[160];
    int on = SendMessageW(h, BM_GETCHECK, 0, 0) == BST_CHECKED, off = !IsWindowEnabled(h);
    int sz, mid;
    HFONT of;
    TEXTMETRICW tm;
    if (cd->hdr.code != NM_CUSTOMDRAW || !wnd_is_button(h) || (type != BS_AUTOCHECKBOX && type != BS_CHECKBOX)) return -1;
    if (cd->dwDrawStage != CDDS_PREPAINT) return CDRF_DODEFAULT;
    of = (HFONT)SelectObject(dc, (HFONT)SendMessageW(h, WM_GETFONT, 0, 0));
    GetTextMetricsW(dc, &tm);
    sz = tm.tmAscent; mid = (r.top + r.bottom) / 2;
    FillRect(dc, &r, g_brBg);
    SetRect(&box, r.left, mid - sz / 2, r.left + sz, mid - sz / 2 + sz);
    round_rect(dc, &box, off ? C_OFF : on ? C_ACCENT : C_FIELD, off ? C_OFFTEXT : on ? C_ACCENT : C_EDGE, 5);
    if (on) {                                                  // the tick
        POINT pt[3] = { { box.left + sz * 2 / 9, mid }, { box.left + sz * 4 / 9, box.bottom - sz * 3 / 11 }, { box.right - sz * 2 / 9, box.top + sz * 3 / 11 } };
        HPEN p = CreatePen(PS_SOLID, sz / 7 > 1 ? sz / 7 : 2, off ? C_OFFTEXT : C_ONACCENT), op = (HPEN)SelectObject(dc, p);
        Polyline(dc, pt, 3);
        SelectObject(dc, op); DeleteObject(p);
    }
    GetWindowTextW(h, s, 160);
    SetRect(&txt, box.right + sz / 2, r.top, r.right, r.bottom);
    SetBkMode(dc, TRANSPARENT); SetTextColor(dc, off ? C_OFFTEXT : C_TEXT);
    DrawTextW(dc, s, -1, &txt, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
    if ((cd->uItemState & CDIS_FOCUS) && !(SendMessageW(h, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS)) {
        RECT f = txt;
        DrawTextW(dc, s, -1, &f, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_CALCRECT);
        f.top = r.top; f.bottom = r.bottom; InflateRect(&f, 2, 0);
        SetBkColor(dc, C_BG); SetTextColor(dc, C_TEXT);
        DrawFocusRect(dc, &f);
    }
    SelectObject(dc, of);
    return CDRF_SKIPDEFAULT;
}
// WM_CTLCOLOR*: dark behind everything, darker-raised text fields (the read-only log and address too). 0: not ours.
static INT_PTR theme_color(HWND dlg, UINT m, HDC dc, HWND c) {
    (void)dlg;
    if (m == WM_CTLCOLORDLG) return (INT_PTR)g_brBg;
    if (m == WM_CTLCOLOREDIT || m == WM_CTLCOLORLISTBOX || (m == WM_CTLCOLORSTATIC && wnd_is_edit(c))) {
        SetTextColor(dc, C_TEXT); SetBkColor(dc, C_FIELD);
        return (INT_PTR)g_brField;
    }
    if (m == WM_CTLCOLORSTATIC || m == WM_CTLCOLORBTN) {
        SetTextColor(dc, IsWindowEnabled(c) ? C_TEXT : C_OFFTEXT); SetBkColor(dc, C_BG); SetBkMode(dc, TRANSPARENT);
        return (INT_PTR)g_brBg;
    }
    return 0;
}

// ---- a window smaller than its layout (a tiling window manager, Wine's wider font, a small screen) ----
// The controls keep their places and scroll: scrollbars appear only while the window is smaller than the layout.
static SIZE g_layout;                    // the client size the dialog was made with
static int g_scrollX, g_scrollY;
static void scroll_to(HWND dlg, int bar, int pos) {
    int *cur = bar == SB_HORZ ? &g_scrollX : &g_scrollY, d;
    SCROLLINFO si;
    si.cbSize = sizeof(si); si.fMask = SIF_POS; si.nPos = pos;
    SetScrollInfo(dlg, bar, &si, TRUE);                      // (clamps it to the range)
    pos = GetScrollPos(dlg, bar);
    if ((d = *cur - pos) == 0) return;
    *cur = pos;
    ScrollWindowEx(dlg, bar == SB_HORZ ? d : 0, bar == SB_VERT ? d : 0, NULL, NULL, NULL, NULL, SW_SCROLLCHILDREN);
    RedrawWindow(dlg, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);   // (the section frames overlap their controls)
}
static void scroll_fit(HWND dlg) {
    static int busy;                                         // (a bar appearing resizes the window: WM_SIZE again)
    int i;
    if (busy || !g_layout.cx) return;
    busy = 1;
    for (i = 0; i < 3; i++) {                                // a bar appearing takes room from the other direction
        RECT r, r2;
        SCROLLINFO si;
        GetClientRect(dlg, &r);
        si.cbSize = sizeof(si); si.fMask = SIF_RANGE | SIF_PAGE; si.nMin = 0;
        si.nMax = g_layout.cx - 1; si.nPage = (UINT)r.right; SetScrollInfo(dlg, SB_HORZ, &si, TRUE);
        si.nMax = g_layout.cy - 1; si.nPage = (UINT)r.bottom; SetScrollInfo(dlg, SB_VERT, &si, TRUE);
        GetClientRect(dlg, &r2);
        if (EqualRect(&r, &r2)) break;
    }
    scroll_to(dlg, SB_HORZ, GetScrollPos(dlg, SB_HORZ));
    scroll_to(dlg, SB_VERT, GetScrollPos(dlg, SB_VERT));
    busy = 0;
}
static void scroll_init(HWND dlg) {
    RECT r;
    MONITORINFO mi;
    GetClientRect(dlg, &r);
    g_layout.cx = r.right; g_layout.cy = r.bottom;
    SetWindowTheme(dlg, L"DarkMode_Explorer", NULL);         // dark scrollbars
    GetWindowRect(dlg, &r);
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(MonitorFromWindow(dlg, MONITOR_DEFAULTTONEAREST), &mi) &&
        (r.right - r.left > mi.rcWork.right - mi.rcWork.left || r.bottom - r.top > mi.rcWork.bottom - mi.rcWork.top)) {   // bigger than the screen
        int w = min(r.right - r.left, mi.rcWork.right - mi.rcWork.left), h = min(r.bottom - r.top, mi.rcWork.bottom - mi.rcWork.top);
        SetWindowPos(dlg, NULL, mi.rcWork.left, mi.rcWork.top, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
    }
    scroll_fit(dlg);
}

static DWORD WINAPI update_thread(LPVOID dlg) {           // a newer Pulp? -> WM_UPDATE
    UpdRelease *r = (UpdRelease *)calloc(1, sizeof(UpdRelease));
    if (r && upd_check(r) && PostMessageW((HWND)dlg, WM_UPDATE, 0, (LPARAM)r)) return 0;
    free(r);
    return 0;
}

// ---------------- Sync options (IDD_SYNC) ----------------
// What else syncs: pulp.ini sync_mv / sync_solo / sync_view are the session's while this FL leads (the leader's go to
// everyone), sync_skip_* turn one off on this FL. The engine says who leads and the session's choices (GUI_SYNC
// "<we lead>\t<mv>\t<solo>\t<view>") and keeps the mixer tracks / channels kept on this FL (GUI_ITEMS lists them,
// "m|c\t<i>\t<kept>\t<name>" lines; GUI_KEEP "m|c\t<i>\t<0/1>" ticks one).
static int g_syncLead = -1, g_syncSess[3];     // -1: no word from the engine yet
static HWND g_syncDlg, g_syncOwner;
static const wchar_t *const SY_INI[3] = { L"sync_mv", L"sync_solo", L"sync_view" };
static const wchar_t *const SY_SKIP[3] = { L"sync_skip_mv", L"sync_skip_solo", L"sync_skip_view" };
static const int SY_SESS[3] = { IDC_SY_MV, IDC_SY_SOLO, IDC_SY_VIEW }, SY_ME[3] = { IDC_SY_MV_ME, IDC_SY_SOLO_ME, IDC_SY_VIEW_ME };
static int ini_on(const wchar_t *k) { wchar_t v[8]; pulpcfg_get(k, v, 8); return v[0] == L'1'; }
static void sync_show(HWND dlg) {
    int k, own = g_netState != NET_ON || g_syncLead != 0;    // ours: we lead, or no session
    for (k = 0; k < 3; k++) {
        CheckDlgButton(dlg, SY_SESS[k], (own ? ini_on(SY_INI[k]) : g_syncSess[k]) ? BST_CHECKED : BST_UNCHECKED);
        EnableWindow(GetDlgItem(dlg, SY_SESS[k]), own);
        CheckDlgButton(dlg, SY_ME[k], ini_on(SY_SKIP[k]) ? BST_UNCHECKED : BST_CHECKED);
    }
    SetDlgItemTextW(dlg, IDC_SY_INFO,
        g_netState != NET_ON ? L"Not in a session. The Session column is what everyone gets when you lead one; untick "
                               L"\"On my FL\" to keep one to yourself."
        : own ? L"You lead this session: the Session column is what everyone gets. Untick \"On my FL\" to keep one to yourself."
              : L"The session leader sets the Session column. Untick \"On my FL\" to keep one to yourself.");
}
static void sync_items(HWND dlg, const wchar_t *t) {
    HWND lm = GetDlgItem(dlg, IDC_SY_MIX), lc = GetDlgItem(dlg, IDC_SY_CH);
    LRESULT tm = SendMessageW(lm, LB_GETTOPINDEX, 0, 0), tc = SendMessageW(lc, LB_GETTOPINDEX, 0, 0);
    SendMessageW(lm, WM_SETREDRAW, FALSE, 0); SendMessageW(lc, WM_SETREDRAW, FALSE, 0);
    SendMessageW(lm, LB_RESETCONTENT, 0, 0); SendMessageW(lc, LB_RESETCONTENT, 0, 0);
    while (*t) {
        const wchar_t *e = wcschr(t, L'\n'), *name = t;
        wchar_t line[200];
        int i = -1, kept = 0, tabs = 0;
        LRESULT at;
        HWND l = t[0] == L'm' ? lm : t[0] == L'c' ? lc : NULL;
        while (*name && *name != L'\n' && tabs < 3) if (*name++ == L'\t') tabs++;
        if (l && tabs == 3 && swscanf_s(t + 1, L"\t%d\t%d", &i, &kept) == 2) {
            swprintf_s(line, 200, L"%s  %.*s", kept ? L"\x2611" : L"\x2610", (int)((e ? e : name + wcslen(name)) - name), name);
            at = SendMessageW(l, LB_ADDSTRING, 0, (LPARAM)line);
            if (at >= 0) SendMessageW(l, LB_SETITEMDATA, (WPARAM)at, (LPARAM)i);
        }
        if (!e) break;
        t = e + 1;
    }
    SendMessageW(lm, LB_SETTOPINDEX, (WPARAM)tm, 0); SendMessageW(lc, LB_SETTOPINDEX, (WPARAM)tc, 0);
    SendMessageW(lm, WM_SETREDRAW, TRUE, 0); SendMessageW(lc, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(lm, NULL, TRUE); InvalidateRect(lc, NULL, TRUE);
}
static INT_PTR CALLBACK sync_proc(HWND dlg, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_DRAWITEM && ((const DRAWITEMSTRUCT *)lp)->CtlType == ODT_BUTTON) { theme_button((const DRAWITEMSTRUCT *)lp); return TRUE; }
    if (m == WM_DRAWITEM && ((const DRAWITEMSTRUCT *)lp)->CtlType == ODT_LISTBOX) { theme_listitem((const DRAWITEMSTRUCT *)lp); return TRUE; }
    if (m == WM_MEASUREITEM && ((MEASUREITEMSTRUCT *)lp)->CtlType == ODT_LISTBOX) { list_measure(dlg, (MEASUREITEMSTRUCT *)lp); return TRUE; }
    if (m >= WM_CTLCOLORMSGBOX && m <= WM_CTLCOLORSTATIC) return theme_color(dlg, m, (HDC)wp, (HWND)lp);
    if (m == WM_NOTIFY) {
        LRESULT r = theme_check((const NMCUSTOMDRAW *)lp);
        if (r == -1) return FALSE;
        SetWindowLongPtrW(dlg, DWLP_MSGRESULT, r);
        return TRUE;
    }
    if (m == WM_INITDIALOG) {
        theme_init(dlg);
        g_syncDlg = dlg; g_syncOwner = (HWND)lp;
        sync_show(dlg);
        SetDlgItemInt(dlg, IDC_SY_LOCK, pulpcfg_lock_s(), FALSE);
        SendDlgItemMessageW(dlg, IDC_SY_LOCK, EM_LIMITTEXT, 2, 0);
        if (!fl_running() || !engine_send(g_syncOwner, GUI_ITEMS, NULL))
            SendDlgItemMessageW(dlg, IDC_SY_MIX, LB_ADDSTRING, 0, (LPARAM)L"(FL isn't running)");
        return TRUE;
    }
    if (m == WM_COMMAND) {
        int id = LOWORD(wp), k;
        for (k = 0; k < 3; k++)
            if (id == SY_SESS[k] || id == SY_ME[k]) {
                int on = IsDlgButtonChecked(dlg, id) == BST_CHECKED;
                if (id == SY_SESS[k]) pulpcfg_set(SY_INI[k], on ? L"1" : NULL);
                else pulpcfg_set(SY_SKIP[k], on ? NULL : L"1");
                engine_send(g_syncOwner, GUI_SETTINGS, NULL);
                return TRUE;
            }
        if ((id == IDC_SY_MIX || id == IDC_SY_CH) && HIWORD(wp) == LBN_SELCHANGE) {   // a click ticks / unticks it
            HWND l = (HWND)lp;
            LRESULT sel = SendMessageW(l, LB_GETCURSEL, 0, 0);
            wchar_t s[400];
            char cmd[48];
            if (sel >= 0 && SendMessageW(l, LB_GETTEXTLEN, (WPARAM)sel, 0) < 400 && SendMessageW(l, LB_GETTEXT, (WPARAM)sel, (LPARAM)s) > 0
                && (s[0] == 0x2611 || s[0] == 0x2610)) {
                sprintf_s(cmd, sizeof(cmd), "%c\t%d\t%d", id == IDC_SY_MIX ? 'm' : 'c', (int)SendMessageW(l, LB_GETITEMDATA, (WPARAM)sel, 0), s[0] == 0x2610);
                engine_send(g_syncOwner, GUI_KEEP, cmd);        // (the engine sends the lists again)
            }
            SendMessageW(l, LB_SETCURSEL, (WPARAM)-1, 0);         // (so the same one can be clicked again)
            return TRUE;
        }
        if (id == IDC_SY_REFRESH) { engine_send(g_syncOwner, GUI_ITEMS, NULL); return TRUE; }
        if (id == IDC_SY_LOCK) {                                  // each valid value is saved and FL told
            if (HIWORD(wp) == EN_CHANGE) {
                UINT s = GetDlgItemInt(dlg, IDC_SY_LOCK, NULL, FALSE);
                wchar_t v[16];
                if (s < 1 || s > PULP_LOCK_S_MAX || (int)s == pulpcfg_lock_s()) return TRUE;
                swprintf_s(v, 16, L"%u", s);
                pulpcfg_set(L"plugin_lock_s", v);
                engine_send(g_syncOwner, GUI_SETTINGS, NULL);
            } else if (HIWORD(wp) == EN_KILLFOCUS) SetDlgItemInt(dlg, IDC_SY_LOCK, pulpcfg_lock_s(), FALSE);
            return TRUE;
        }
        if (id == IDOK || id == IDCANCEL) { g_syncDlg = NULL; EndDialog(dlg, id); return TRUE; }
    }
    return FALSE;
}

// ---------------- Host options (IDD_HOSTOPTS): pulp.ini host_upnp / host_max_people / host_leaderctl / host_merge ----------------
// (owner: the main window; hosting reads them when it starts, max people and leader controls apply at once)
static INT_PTR CALLBACK hostopts_proc(HWND dlg, UINT m, WPARAM wp, LPARAM lp) {
    static HWND owner;
    if (m == WM_DRAWITEM && ((const DRAWITEMSTRUCT *)lp)->CtlType == ODT_BUTTON) { theme_button((const DRAWITEMSTRUCT *)lp); return TRUE; }
    if (m >= WM_CTLCOLORMSGBOX && m <= WM_CTLCOLORSTATIC) return theme_color(dlg, m, (HDC)wp, (HWND)lp);
    if (m == WM_NOTIFY) {
        LRESULT r = theme_check((const NMCUSTOMDRAW *)lp);
        if (r == -1) return FALSE;
        SetWindowLongPtrW(dlg, DWLP_MSGRESULT, r);
        return TRUE;
    }
    if (m == WM_INITDIALOG) {
        wchar_t v[16];
        int on = host_running();
        owner = (HWND)lp;
        theme_init(dlg);
        CheckDlgButton(dlg, IDC_H_UPNP, ini_is(L"host_upnp", L"0") ? BST_UNCHECKED : BST_CHECKED);
        pulpcfg_get(L"host_max_people", v, 16); SetDlgItemTextW(dlg, IDC_H_MAXPEOPLE, v[0] ? v : L"8");
        SendDlgItemMessageW(dlg, IDC_H_MAXPEOPLE, EM_LIMITTEXT, 2, 0);
        CheckDlgButton(dlg, IDC_H_LEADERCTL, ini_is(L"host_leaderctl", L"1") ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(dlg, IDC_H_MERGE, ini_is(L"host_merge", L"1") ? BST_CHECKED : BST_UNCHECKED);
        EnableWindow(GetDlgItem(dlg, IDC_H_UPNP), !on);
        EnableWindow(GetDlgItem(dlg, IDC_H_MERGE), !on);
        EnableWindow(GetDlgItem(dlg, IDC_H_LEADERCTL), IsDlgButtonChecked(owner, IDC_H_ALSOFL) != BST_CHECKED);
        SetDlgItemTextW(dlg, IDC_HO_INFO, on ? L"UPnP and note merging change the next time you host." : L"");
        return TRUE;
    }
    if (m != WM_COMMAND) return FALSE;
    switch (LOWORD(wp)) {
    case IDC_H_UPNP: pulpcfg_set(L"host_upnp", IsDlgButtonChecked(dlg, IDC_H_UPNP) == BST_CHECKED ? L"1" : L"0"); return TRUE;
    case IDC_H_MERGE: pulpcfg_set(L"host_merge", IsDlgButtonChecked(dlg, IDC_H_MERGE) == BST_CHECKED ? L"1" : NULL); return TRUE;
    case IDC_H_LEADERCTL:
        pulpcfg_set(L"host_leaderctl", IsDlgButtonChecked(dlg, IDC_H_LEADERCTL) == BST_CHECKED ? L"1" : NULL);
        leader_ctl_apply(owner);
        return TRUE;
    case IDC_H_MAXPEOPLE: if (HIWORD(wp) == EN_KILLFOCUS) max_people_apply(dlg); return TRUE;
    case IDOK: case IDCANCEL: max_people_apply(dlg); EndDialog(dlg, IDOK); return TRUE;
    }
    return FALSE;
}

// ---------------- Settings (IDD_SETTINGS): what the main window doesn't need every day ----------------
// (owner: the main window, which shows the log lines and talks to the engine)
static INT_PTR CALLBACK settings_proc(HWND dlg, UINT m, WPARAM wp, LPARAM lp) {
    static HWND owner;
    if (m == WM_DRAWITEM && ((const DRAWITEMSTRUCT *)lp)->CtlType == ODT_BUTTON) { theme_button((const DRAWITEMSTRUCT *)lp); return TRUE; }
    if (m >= WM_CTLCOLORMSGBOX && m <= WM_CTLCOLORSTATIC) return theme_color(dlg, m, (HDC)wp, (HWND)lp);
    if (m == WM_NOTIFY) {
        LRESULT r = theme_check((const NMCUSTOMDRAW *)lp);
        if (r == -1) return FALSE;
        SetWindowLongPtrW(dlg, DWLP_MSGRESULT, r);
        return TRUE;
    }
    if (m == WM_INITDIALOG) {
        int on, bm = pulpcfg_backup_min(&on);
        owner = (HWND)lp;
        theme_init(dlg);
        CheckDlgButton(dlg, IDC_M_AUTOATTACH, pulpcfg_auto_attach() ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(dlg, IDC_S_CURSORS, pulpcfg_show_cursors() ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(dlg, IDC_S_DISCORD, pulpcfg_discord() ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(dlg, IDC_S_DCSONG, pulpcfg_discord_song() ? BST_CHECKED : BST_UNCHECKED);
        EnableWindow(GetDlgItem(dlg, IDC_S_DCSONG), pulpcfg_discord());
        CheckDlgButton(dlg, IDC_M_BACKUP, on ? BST_CHECKED : BST_UNCHECKED);
        SetDlgItemInt(dlg, IDC_M_BACKUPMIN, bm, FALSE);
        SendDlgItemMessageW(dlg, IDC_M_BACKUPMIN, EM_LIMITTEXT, 3, 0);
        CheckDlgButton(dlg, IDC_S_DETAIL, pulpcfg_log_detailed() ? BST_CHECKED : BST_UNCHECKED);
        {
            wchar_t v[128];
            pulpcfg_get(L"song_name", v, 128); SetDlgItemTextW(dlg, IDC_M_SONG, v);
            SendDlgItemMessageW(dlg, IDC_M_SONG, EM_LIMITTEXT, 80, 0);
        }
        return TRUE;
    }
    if (m != WM_COMMAND) return FALSE;
    switch (LOWORD(wp)) {
    case IDC_M_AUTOATTACH: {
        int on = IsDlgButtonChecked(dlg, IDC_M_AUTOATTACH) == BST_CHECKED;
        pulpcfg_set(L"auto_attach", on ? NULL : L"0");
        if (on && !fl_running()) { adopt_running_fl(owner); session_buttons(owner); }
        main_log(owner, on ? L"Attach to FL automatically: Pulp uses the FL that's running (or starts one)."
                           : L"Attach to FL automatically off: Join asks which FL Studio to use.");
        return TRUE; }
    case IDC_M_CHANGEFL:
        if (DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_SETUP), dlg, setup_proc, 0) == IDOK) {
            wchar_t v[128];
            pulpcfg_get(L"name", v, 128); SetDlgItemTextW(owner, IDC_M_NAME, v);
            main_flinfo(owner);
        }
        return TRUE;
    case IDC_S_CURSORS:                  // the others' mouse arrows in this FL
        pulpcfg_set(L"show_cursors", IsDlgButtonChecked(dlg, IDC_S_CURSORS) == BST_CHECKED ? NULL : L"0");
        engine_send(owner, GUI_SETTINGS, NULL);
        return TRUE;
    case IDC_S_DISCORD:
        pulpcfg_set(L"discord", IsDlgButtonChecked(dlg, IDC_S_DISCORD) == BST_CHECKED ? NULL : L"0");
        EnableWindow(GetDlgItem(dlg, IDC_S_DCSONG), pulpcfg_discord());
        main_discord();
        return TRUE;
    case IDC_S_DCSONG:
        pulpcfg_set(L"discord_song", IsDlgButtonChecked(dlg, IDC_S_DCSONG) == BST_CHECKED ? L"1" : NULL);
        main_discord();
        return TRUE;
    case IDC_M_BACKUP:
        pulpcfg_set(L"backup_on", IsDlgButtonChecked(dlg, IDC_M_BACKUP) ? L"1" : L"0");
        engine_send(owner, GUI_SETTINGS, NULL);
        return TRUE;
    case IDC_M_BACKUPMIN: {              // valid values saved as typed; leaving the box shows the saved one
        int on;
        UINT v = GetDlgItemInt(dlg, IDC_M_BACKUPMIN, NULL, FALSE);
        if (HIWORD(wp) == EN_CHANGE && v >= 1 && v <= 240 && (int)v != pulpcfg_backup_min(&on)) {
            wchar_t t[16];
            swprintf_s(t, 16, L"%u", v);
            pulpcfg_set(L"backup_min", t);
            engine_send(owner, GUI_SETTINGS, NULL);
        } else if (HIWORD(wp) == EN_KILLFOCUS) SetDlgItemInt(dlg, IDC_M_BACKUPMIN, pulpcfg_backup_min(&on), FALSE);
        return TRUE; }
    case IDC_M_PROJDIR: pick_projects_dir(owner); return TRUE;
    case IDC_M_SHARED: { wchar_t d[MAX_PATH * 2]; pulpcfg_shared_dir(d, MAX_PATH * 2); open_folder(d); return TRUE; }
    case IDC_S_DETAIL: {
        int on = IsDlgButtonChecked(dlg, IDC_S_DETAIL) == BST_CHECKED;
        pulpcfg_set(L"log_detailed", on ? L"1" : NULL);
        engine_send(owner, GUI_SETTINGS, NULL);
        main_log(owner, on ? L"Detailed log on: every change sent and received goes into Pulp's log file, and this window "
                             L"shows nearly everything. \"Export log...\" saves it all to send."
                           : L"Detailed log off.");
        return TRUE; }
    case IDC_M_CRASHES: { wchar_t d[MAX_PATH * 2]; crash_dir(d, MAX_PATH * 2); open_folder(d); return TRUE; }
    case IDC_M_CLEARCACHE: clear_cache(owner); return TRUE;
    case IDC_M_SONG:                     // typed in while FL runs: an untitled project gets it now
        if (HIWORD(wp) == EN_KILLFOCUS) { main_save_song(dlg); engine_send(owner, GUI_SETTINGS, NULL); }
        return TRUE;
    case IDOK: case IDCANCEL: main_save_song(dlg); engine_send(owner, GUI_SETTINGS, NULL); EndDialog(dlg, IDOK); return TRUE;
    }
    return FALSE;
}

static INT_PTR CALLBACK main_proc(HWND dlg, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_DRAWITEM:
        if (((const DRAWITEMSTRUCT *)lp)->CtlType == ODT_BUTTON) { theme_button((const DRAWITEMSTRUCT *)lp); return TRUE; }
        if (((const DRAWITEMSTRUCT *)lp)->CtlType == ODT_LISTBOX) { theme_listitem((const DRAWITEMSTRUCT *)lp); return TRUE; }
        break;
    case WM_MEASUREITEM:                 // (the people list; comes before WM_INITDIALOG)
        if (((MEASUREITEMSTRUCT *)lp)->CtlType == ODT_LISTBOX) { list_measure(dlg, (MEASUREITEMSTRUCT *)lp); return TRUE; }
        break;
    case WM_CTLCOLORDLG: case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: case WM_CTLCOLORBTN:
        return theme_color(dlg, m, (HDC)wp, (HWND)lp);
    case WM_CONTEXTMENU:                 // the people list's host controls
        if ((HWND)wp == GetDlgItem(dlg, IDC_PL_LIST)) { people_menu(dlg, lp); return TRUE; }
        break;
    case WM_NOTIFY: {
        LRESULT r = theme_check((const NMCUSTOMDRAW *)lp);
        if (r == -1) break;
        SetWindowLongPtrW(dlg, DWLP_MSGRESULT, r);
        return TRUE; }
    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)lp)->ptMinTrackSize.x = 320;
        ((MINMAXINFO *)lp)->ptMinTrackSize.y = 240;
        return TRUE;
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) scroll_fit(dlg);
        break;
    case WM_HSCROLL: case WM_VSCROLL: {  // the window's own bars (the log's are its own)
        int bar = m == WM_HSCROLL ? SB_HORZ : SB_VERT;
        SCROLLINFO si;
        if (lp) break;
        si.cbSize = sizeof(si); si.fMask = SIF_ALL;
        GetScrollInfo(dlg, bar, &si);
        switch (LOWORD(wp)) {
        case SB_LINEUP: si.nPos -= 24; break;
        case SB_LINEDOWN: si.nPos += 24; break;
        case SB_PAGEUP: si.nPos -= (int)si.nPage; break;
        case SB_PAGEDOWN: si.nPos += (int)si.nPage; break;
        case SB_THUMBTRACK: case SB_THUMBPOSITION: si.nPos = si.nTrackPos; break;
        case SB_TOP: si.nPos = 0; break;
        case SB_BOTTOM: si.nPos = si.nMax; break;
        }
        scroll_to(dlg, bar, si.nPos);
        return TRUE; }
    case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL: {   // (the log scrolls itself; a wheel elsewhere comes here) Shift+wheel: sideways
        int d = GET_WHEEL_DELTA_WPARAM(wp) * 48 / WHEEL_DELTA;
        if (m == WM_MOUSEHWHEEL) scroll_to(dlg, SB_HORZ, g_scrollX + d);
        else if (GET_KEYSTATE_WPARAM(wp) & MK_SHIFT) scroll_to(dlg, SB_HORZ, g_scrollX - d);
        else scroll_to(dlg, SB_VERT, g_scrollY - d);
        return TRUE; }
    case WM_INITDIALOG: {
        wchar_t v[512];
        HICON ic = LoadIconW(g_inst, L"IDI_PULP");
        theme_init(dlg);
        if (ic) { SendMessageW(dlg, WM_SETICON, ICON_BIG, (LPARAM)ic); SendMessageW(dlg, WM_SETICON, ICON_SMALL, (LPARAM)ic); }
        SetWindowTextW(dlg, L"Pulp v." PULP_VERSION_W);
        pulpcfg_get(L"name", v, 512); SetDlgItemTextW(dlg, IDC_M_NAME, v);
        SendDlgItemMessageW(dlg, IDC_M_NAME, EM_LIMITTEXT, 64, 0);
        // (no cue banner: Windows draws it in a fixed grey that is too faint on the dark theme; the label says it)
        main_flinfo(dlg);
        pulpcfg_get(L"server_url", v, 512); SetDlgItemTextW(dlg, IDC_J_URL, v);
        secret_get_w(L"server_pw", v, 512); SetDlgItemTextW(dlg, IDC_J_PW, v);
        CheckDlgButton(dlg, IDC_J_REMEMBER, v[0] ? BST_CHECKED : BST_UNCHECKED);
        SecureZeroMemory(v, sizeof(v));
        pulpcfg_get(L"host_port", v, 512); SetDlgItemTextW(dlg, IDC_H_PORT, v[0] ? v : L"8080");
        max_people_apply(NULL);
        secret_get_w(L"host_pw", v, 512); SetDlgItemTextW(dlg, IDC_H_PW, v);
        SecureZeroMemory(v, sizeof(v));
        pulpcfg_get(L"host_alsofl", v, 512); CheckDlgButton(dlg, IDC_H_ALSOFL, wcscmp(v, L"1") == 0 ? BST_CHECKED : BST_UNCHECKED);
        leader_ctl_apply(dlg);
        main_host_controls(dlg, 0);
        SendDlgItemMessageW(dlg, IDC_S_LOG, EM_SETLIMITTEXT, 0, 0);
        SetDlgItemTextW(dlg, IDC_S_STATUS, L"FL isn't running.");
        if (pulpcfg_auto_attach()) adopt_running_fl(dlg);
        else main_log(dlg, L"Attach to FL automatically is off (Settings...): Join asks which FL Studio to use.");
        {   // Wine (Linux, macOS): said in the log, so an exported log shows it
            typedef const char *(CDECL *wine_ver_fn)(void);
            wine_ver_fn wv = (wine_ver_fn)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "wine_get_version");
            if (wv) { swprintf_s(v, 512, L"Running under Wine %hs. If this window is cut off, scroll it or make it bigger.", wv()); main_log(dlg, v); }
        }
        session_buttons(dlg);
        scroll_init(dlg);
        if (pulpcfg_auto_update()) { HANDLE th = CreateThread(NULL, 0, update_thread, dlg, 0, NULL); if (th) CloseHandle(th); }
        return TRUE;
    }
    case WM_UPDATE: {                    // a newer Pulp on GitHub (update.h)
        UpdRelease *r = (UpdRelease *)lp;
        wchar_t msg[700], err[600], exe[MAX_PATH];
        if (fl_running() || host_running() || FindWindowExW(HWND_MESSAGE, NULL, L"PulpTasks", NULL)) {
            swprintf_s(msg, 700, L"Pulp %hs is out (this is v.%s). To update, close FL Studio, stop hosting and start Pulp again.", r->tag, PULP_VERSION_W);
            main_log(dlg, msg);
        } else {
            swprintf_s(msg, 700, L"Pulp %hs is out (this is v.%s).\n\nUpdate now? Pulp downloads it from GitHub, checks each file against "
                       L"the SHA-256 GitHub has for it, and starts again.\n\n(Everyone in a session needs the same Pulp.)", r->tag, PULP_VERSION_W);
            if (MessageBoxW(dlg, msg, L"Pulp update", MB_YESNO | MB_ICONINFORMATION) == IDYES) {
                STARTUPINFOW si = { sizeof(si) };
                PROCESS_INFORMATION pi;
                HCURSOR c = SetCursor(LoadCursor(NULL, IDC_WAIT));
                // ponytail: downloads on the window's thread (two small files, 30 s timeouts); a progress bar if that hurts
                if (upd_install(r, err, 600)) {
                    GetModuleFileNameW(NULL, exe, MAX_PATH);         // (the new one now)
                    if (CreateProcessW(exe, NULL, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
                    else fail_box(dlg, L"Pulp updated to %hs. Start it again.", r->tag);
                    free(r);
                    EndDialog(dlg, 0);
                    return TRUE;
                }
                SetCursor(c);
                fail_box(dlg, L"Pulp couldn't update: %s\n\nThis Pulp (v.%s) is unchanged. The new one is on "
                         L"https://github.com/%hs/releases/latest", err, PULP_VERSION_W, PULP_UPDATE_REPO);
            }
        }
        free(r);
        return TRUE;
    }
    case WM_COPYDATA: {                  // from our FL's engine: its status or a log line
        const COPYDATASTRUCT *cd = (const COPYDATASTRUCT *)lp;
        static wchar_t w[16384];
        if (wp) g_engine = (HWND)wp;
        if (cd->dwData == GUI_ITEMS && cd->lpData && cd->cbData) {   // (can be long: hundreds of channels)
            wchar_t *b = (wchar_t *)malloc(((size_t)cd->cbData + 1) * sizeof(wchar_t));
            int n = b ? MultiByteToWideChar(CP_UTF8, 0, (const char *)cd->lpData, (int)cd->cbData, b, (int)cd->cbData) : 0;
            if (b) { b[n > 0 ? n : 0] = 0; if (g_syncDlg) sync_items(g_syncDlg, b); free(b); }
            SetWindowLongPtrW(dlg, DWLP_MSGRESULT, TRUE);
            return TRUE;
        }
        if (cd->lpData && cd->cbData) {
            int n = MultiByteToWideChar(CP_UTF8, 0, (const char *)cd->lpData, (int)cd->cbData, w, 16383);
            w[n > 0 ? n : 0] = 0;
            if (cd->dwData == GUI_STATUS) {
                wchar_t *tab = wcschr(w, L'\t');
                g_netState = _wtoi(w);
                SetDlgItemTextW(dlg, IDC_S_STATUS, tab ? tab + 1 : w);
                session_buttons(dlg);
                main_people(dlg);
                if (g_netState != NET_ON) g_syncLead = -1;
                if (g_syncDlg) sync_show(g_syncDlg);
            } else if (cd->dwData == GUI_SYNC) {
                if (swscanf_s(w, L"%d\t%d\t%d\t%d", &g_syncLead, &g_syncSess[0], &g_syncSess[1], &g_syncSess[2]) != 4) g_syncLead = -1;
                if (g_syncDlg) sync_show(g_syncDlg);
            } else if (cd->dwData == GUI_PEOPLE) { people_from_engine(w); main_people(dlg); }
            else if (cd->dwData == GUI_LOG) main_log(dlg, w);
            else if (cd->dwData == GUI_SONG) {
                wchar_t *tab = wcschr(w, L'\t');
                g_songBpm = (unsigned)_wtoi(w);
                wcsncpy_s(g_song, MAX_PATH, tab ? tab + 1 : L"", _TRUNCATE);
                main_discord();
            }
            else if (cd->dwData == GUI_ALERT) {    // shown after this message returns (FL's sender doesn't wait on it)
                main_log(dlg, w);
                PostMessageW(dlg, WM_ALERT, 0, (LPARAM)_wcsdup(w));
            }
        }
        SetWindowLongPtrW(dlg, DWLP_MSGRESULT, TRUE);
        return TRUE;
    }
    case WM_PULP_FAULT:                  // something in our FL faulted: that thread waits for this
        SetWindowLongPtrW(dlg, DWLP_MSGRESULT, fault_dump((DWORD)(wp >> 32), (DWORD)wp, (EXCEPTION_POINTERS *)lp));
        return TRUE;
    case WM_TIMER:
        if (wp == ATTACH_TIMER) { attach_tick(dlg); return TRUE; }
        break;
    case WM_ALERT: {                     // the session leader left, the connection dropped...
        wchar_t *t = (wchar_t *)lp;
        ShowWindow(dlg, SW_RESTORE);
        FlashWindow(dlg, TRUE);
        MessageBoxW(dlg, t, L"Pulp", MB_OK | MB_ICONWARNING | MB_TOPMOST | MB_SETFOREGROUND);
        free(t);
        return TRUE;
    }
    case WM_FL_EXITED:
        if ((HANDLE)wp != g_flProc) return TRUE;   // an FL from before
        crash_collect(dlg, g_flProc);
        CloseHandle(g_flProc);
        g_flProc = NULL; g_engine = NULL; g_netState = NET_OFF; g_engPlN = 0;
        SetDlgItemTextW(dlg, IDC_S_STATUS, L"FL isn't running.");
        main_log(dlg, L"FL closed.");
        session_buttons(dlg);
        main_people(dlg);
        return TRUE;
    case WM_CTLCOLORSTATIC:              // the status in the color of the connection; the rest: theme_color
        if ((HWND)lp == GetDlgItem(dlg, IDC_S_STATUS)) {
            HDC dc = (HDC)wp;
            SetTextColor(dc, g_netState == NET_ON ? RGB(0x5f, 0xd3, 0x8d) : g_netState == NET_CONNECTING ? RGB(0xf0, 0xb3, 0x5a)
                           : g_netState == NET_ERR ? RGB(0xff, 0x7a, 0x70) : C_MUTED);
            SetBkMode(dc, TRANSPARENT);
            return (INT_PTR)g_brBg;
        }
        return theme_color(dlg, m, (HDC)wp, (HWND)lp);   // (the log and the address are read-only edits: white)
    case WM_HOST_LOG:
        main_log(dlg, (const wchar_t *)lp);
        free((void *)lp);
        return TRUE;
    case WM_HOST_PEERS:
        main_people(dlg);
        return TRUE;
    case WM_UPNP_DONE: {
        wchar_t *ext = (wchar_t *)lp, msg[400], share[128];
        if (!host_running()) { if (wp) host_upnp(g_hostPort, 0, NULL, 0); free(ext); return TRUE; }   // stopped meanwhile
        g_upnpOn = (int)wp;
        if (wp && ext && !private_ip(ext)) {
            swprintf_s(share, 128, L"ws://%s:%d", ext, g_hostPort);
            SetDlgItemTextW(dlg, IDC_H_SHARE, share);
            swprintf_s(msg, 400, L"Over the internet: %s (port opened on your router).", share);
            main_log(dlg, msg);
        } else if (wp) {
            swprintf_s(msg, 400, L"Your router opened the port, but its address (%s) isn't reachable from the internet (your provider "
                                 L"shares one address between customers). Friends outside can't join directly: use a VPN like Tailscale.",
                       ext ? ext : L"unknown");
            main_log(dlg, msg);
        } else {
            swprintf_s(msg, 400, L"Your router didn't open the port (UPnP off or not supported). For people outside your network, "
                                 L"forward TCP port %d to %s in your router.", g_hostPort, g_lan);
            main_log(dlg, msg);
        }
        main_host_status(dlg, wp && ext && !private_ip(ext) ? msg : L"Outside your network: see the log below.");
        free(ext);
        return TRUE;
    }
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_J_JOIN: main_join(dlg); return TRUE;
        case IDC_J_ROOMS: main_rooms(dlg); return TRUE;
        case IDC_H_START:
            if (host_running()) {
                if (MessageBoxW(dlg, L"Stop hosting? Everyone connected to this PC is disconnected.", L"Pulp", MB_YESNO | MB_ICONQUESTION) != IDYES) return TRUE;
                main_host_stop();
                main_host_controls(dlg, 0);
            } else main_host_start(dlg);
            return TRUE;
        case IDC_H_COPY: main_copy(dlg); return TRUE;
        case IDC_H_ALSOFL: leader_ctl_apply(dlg); return TRUE;
        case IDC_H_OPTIONS: DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_HOSTOPTS), dlg, hostopts_proc, (LPARAM)dlg); return TRUE;
        case IDC_S_SYNCOPTS: DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_SYNC), dlg, sync_proc, (LPARAM)dlg); return TRUE;
        case IDC_S_EXPORT: export_log(dlg); return TRUE;
        case IDC_S_RESYNC:
            if (MessageBoxW(dlg, L"Load the session leader's project again, so this FL matches the host?\n\n"
                                 L"Changes you made that haven't reached the others yet may be lost.\n\n"
                                 L"(If you are the session leader, everyone else loads your project instead, and "
                                 L"their changes that haven't reached you yet may be lost.)",
                            L"Resync from host", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) == IDOK)
                engine_send(dlg, GUI_RESYNC, NULL);
            return TRUE;
        case IDC_M_PROJECTS: { wchar_t d[MAX_PATH * 2]; pulpcfg_projects_dir(d, MAX_PATH * 2); open_folder(d); return TRUE; }
        case IDC_M_SETTINGS: DialogBoxParamW(g_inst, MAKEINTRESOURCEW(IDD_SETTINGS), dlg, settings_proc, (LPARAM)dlg); return TRUE;
        case IDC_M_OPENFL:
            if (!main_save_name(dlg) || fl_running()) return TRUE;
            main_launch(dlg, NULL, NULL);
            return TRUE;
        case IDCANCEL:
            if (host_running()) {
                if (MessageBoxW(dlg, L"You're hosting: closing Pulp ends the session for everyone. Close anyway?", L"Pulp",
                                MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES) return TRUE;
                main_host_stop();
            }
            if (fl_running())                              // Pulp stays loaded in that FL until it restarts
                MessageBoxW(dlg, L"FL Studio stays open, with Pulp still loaded in it.\n\n"
                                 L"When you're done using Pulp, close FL Studio and open it again before working on "
                                 L"your own: some strange behavior can be left over in FL until it restarts.",
                            L"Pulp", MB_OK | MB_ICONINFORMATION);
            EndDialog(dlg, IDCANCEL);
            return TRUE;
        }
        break;
    }
    return FALSE;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show) {
    int argc = 0, i, setup = 0;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    (void)prev; (void)cmd; (void)show;
    for (i = 1; i < argc; i++)
        if (_wcsicmp(argv[i], L"--setup") == 0 || _wcsicmp(argv[i], L"/setup") == 0) setup = 1;
    LocalFree(argv);
    g_inst = inst;

    SetProcessDPIAware();
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    upd_cleanup();                                        // the files an update replaced
    if (setup || !config_ok()) {
        if (DialogBoxParamW(inst, MAKEINTRESOURCEW(IDD_SETUP), NULL, setup_proc, 0) != IDOK) return 1;
    }
    {   // dev loop (restart_test.ps1): PULP_AUTOCONNECT in the environment starts FL connected, no window
        wchar_t url[600], pw[256], dir[MAX_PATH * 2];
        if (GetEnvironmentVariableW(L"PULP_AUTOCONNECT", url, 600) > 0) {
            HANDLE p;
            if (!GetEnvironmentVariableW(L"PULP_PASSWORD", pw, 256)) pw[0] = 0;
            pulpcfg_get(L"fl_dir", dir, MAX_PATH * 2);
            p = launch(dir, url, pw, NULL);
            if (p) CloseHandle(p);
            return p ? 0 : 1;
        }
    }
    DialogBoxParamW(inst, MAKEINTRESOURCEW(IDD_MAIN), NULL, main_proc, 0);
    CoUninitialize();
    return 0;
}
