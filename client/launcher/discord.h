// Discord status ("Playing Pulp"): that this PC is in a session or hosts one, for how long, and with how many
// people; the song's name and tempo too if that is turned on (pulp.ini discord_song). Nothing else goes out: nobody's
// name, no address or password. Discord's own local RPC: its desktop app
// listens on \\.\pipe\discord-ipc-0 to 9; a frame is u32 opcode, u32 length, JSON, written in one piece
// (docs.discord.com/developers/topics/rpc). Closing the pipe takes the status away again.
// Everything on the pipe happens on this thread: a Discord that hangs never holds up Pulp's window.
#pragma once
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#ifndef PULP_DISCORD_APP
#define PULP_DISCORD_APP "1587379799737897136"   // the application "Pulp" on discord.com/developers ("": no status). Not a secret.
#endif
#ifndef DISCORD_PIPE
#define DISCORD_PIPE L"\\\\.\\pipe\\discord-ipc-%d"
#endif
#ifndef DISCORD_GAP_MS
#define DISCORD_GAP_MS 5000                 // between two updates (Discord takes 5 in 20 s)
#endif
#define DISCORD_RETRY_MS 15000              // looks for Discord again this often while there is something to show
#define DISCORD_MAX 65536

enum { DC_HANDSHAKE, DC_FRAME, DC_CLOSE, DC_PING, DC_PONG };
enum { DC_NONE, DC_SESSION, DC_HOSTING };   // DC_HOSTING: this PC hosts, but its FL isn't in the session
static SRWLOCK g_dcLock = SRWLOCK_INIT;     // the next two
static LONG g_dcWant;                       // people * 4 + DC_*
static char g_dcSong[256];                  // UTF-8, fit for JSON: "<song> . 140 BPM" ("": not shown)
static HANDLE g_dcWake;

static int discord_write(HANDLE p, DWORD op, const char *d, DWORD n) {
    char b[1024];
    DWORD w = 0;
    if (n > sizeof(b) - 8) return 0;
    memcpy(b, &op, 4); memcpy(b + 4, &n, 4); memcpy(b + 8, d, n);
    return WriteFile(p, b, n + 8, &w, NULL) && w == n + 8;
}
// Exactly n bytes, or 0: the pipe is gone, or they don't come within ms.
static int discord_read(HANDLE p, void *d, DWORD n, DWORD ms) {
    DWORD t0 = GetTickCount(), have = 0, r = 0;
    for (;;) {
        if (!PeekNamedPipe(p, NULL, 0, NULL, &have, NULL)) return 0;
        if (have >= n) return !n || (ReadFile(p, d, n, &r, NULL) && r == n);
        if (GetTickCount() - t0 >= ms) return 0;
        Sleep(20);
    }
}
// The next frame: its opcode, the text in out (cut to cap); -1: none.
static int discord_frame(HANDLE p, char *out, DWORD cap, DWORD ms) {
    DWORD h[2], n;
    char skip[512];
    if (!discord_read(p, h, 8, ms) || h[0] > DC_PONG || h[1] > DISCORD_MAX) return -1;
    n = h[1] < cap - 1 ? h[1] : cap - 1;
    if (!discord_read(p, out, n, 2000)) return -1;
    out[n] = 0;
    for (h[1] -= n; h[1]; h[1] -= n) {
        n = h[1] < sizeof(skip) ? h[1] : sizeof(skip);
        if (!discord_read(p, skip, n, 2000)) return -1;
    }
    return (int)h[0];
}
static HANDLE discord_open(void) {
    char b[1024];
    wchar_t name[64];
    int i;
    for (i = 0; i < 10; i++) {
        HANDLE p;
        swprintf_s(name, 64, DISCORD_PIPE, i);
        p = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, NULL, OPEN_EXISTING, SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, NULL);
        if (p == INVALID_HANDLE_VALUE) continue;
        sprintf_s(b, sizeof(b), "{\"v\":1,\"client_id\":\"%s\"}", PULP_DISCORD_APP);
        if (discord_write(p, DC_HANDSHAKE, b, (DWORD)strlen(b)) && discord_frame(p, b, sizeof(b), 5000) == DC_FRAME) return p;   // READY
        CloseHandle(p);
    }
    return INVALID_HANDLE_VALUE;
}
// Takes what Discord sent (answers to our updates, pings). 0: it closed the pipe.
static int discord_drain(HANDLE p) {
    char b[1000];
    DWORD have = 0;
    while (PeekNamedPipe(p, NULL, 0, NULL, &have, NULL)) {
        int op;
        if (!have) return 1;
        op = discord_frame(p, b, sizeof(b), 2000);
        if (op < 0 || op == DC_CLOSE) return 0;
        if (op == DC_PING && !discord_write(p, DC_PONG, b, (DWORD)strlen(b))) return 0;
    }
    return 0;
}
static void discord_activity(char *out, size_t cap, LONG want, const char *song, time_t since) {
    static unsigned nonce;
    int n = want / 4, host = want % 4 == DC_HOSTING, others = host ? n : n - 1;
    char who[48];
    if (others < 1) strcpy_s(who, sizeof(who), "Waiting for others");
    else sprintf_s(who, sizeof(who), host ? "%d %s in it" : "With %d %s", others, host ? (others == 1 ? "person" : "people") : others == 1 ? "other" : "others");
    sprintf_s(out, cap, "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":%lu,\"activity\":{\"details\":\"%s\",\"state\":\"%s\","
              "\"timestamps\":{\"start\":%lld}}},\"nonce\":\"%u\"}", GetCurrentProcessId(),
              song[0] ? song : host ? "Hosting an FL Studio session" : "In an FL Studio session", who, (long long)since, ++nonce);
}
static DWORD WINAPI discord_thread(LPVOID unused) {
    HANDLE p = INVALID_HANDLE_VALUE;
    LONG want = 0, shown = 0;
    char song[sizeof(g_dcSong)] = "", shownSong[sizeof(g_dcSong)] = "";
    time_t since = 0;
    (void)unused;
    for (;;) {
        WaitForSingleObject(g_dcWake, p != INVALID_HANDLE_VALUE ? 2000 : want ? DISCORD_RETRY_MS : INFINITE);
        AcquireSRWLockShared(&g_dcLock);
        want = g_dcWant; strcpy_s(song, sizeof(song), g_dcSong);
        ReleaseSRWLockShared(&g_dcLock);
        since = !want ? 0 : since ? since : time(NULL);
        if (p != INVALID_HANDLE_VALUE && (!want || !discord_drain(p))) { CloseHandle(p); p = INVALID_HANDLE_VALUE; }
        if (want && p == INVALID_HANDLE_VALUE) { p = discord_open(); shown = 0; }
        if (p != INVALID_HANDLE_VALUE && (want != shown || strcmp(song, shownSong))) {
            char b[600];
            discord_activity(b, sizeof(b), want, song, since);
            if (discord_write(p, DC_FRAME, b, (DWORD)strlen(b))) { shown = want; strcpy_s(shownSong, sizeof(shownSong), song); }
            Sleep(DISCORD_GAP_MS);
        }
    }
}
// "<name> . 140 BPM", the name cut to 60 characters (Discord takes 128 in all), without what JSON has to escape.
static void discord_song(char *out, int cap, const wchar_t *name, unsigned bpm) {
    wchar_t s[61], w[100], *c;
    size_t n;
    wcsncpy_s(s, 61, name[0] ? name : L"In an FL Studio session", _TRUNCATE);
    n = wcslen(s);
    if (n && IS_HIGH_SURROGATE(s[n - 1])) s[n - 1] = 0;                    // (cut inside a character)
    swprintf_s(w, 100, L"%s \x00B7 %g BPM", s, bpm / 1000.0);
    for (c = w; *c; c++) if (*c < 32 || *c == L'"' || *c == L'\\') *c = L'\'';
    if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, out, cap, NULL, NULL)) out[0] = 0;
}
// The window's thread, whenever something changed. mode DC_NONE: show nothing. bpm: tempo * 1000; 0 leaves the song out.
static void discord_show(int mode, int people, const wchar_t *name, unsigned bpm) {
    LONG want = mode ? people * 4 + mode : 0;
    char song[sizeof(g_dcSong)] = "";
    if (mode == DC_SESSION && bpm) discord_song(song, sizeof(song), name, bpm);
    if (!PULP_DISCORD_APP[0] || (want == g_dcWant && !strcmp(song, g_dcSong))) return;    // (only this thread writes them)
    AcquireSRWLockExclusive(&g_dcLock);
    g_dcWant = want; strcpy_s(g_dcSong, sizeof(g_dcSong), song);
    ReleaseSRWLockExclusive(&g_dcLock);
    if (!g_dcWake) {
        HANDLE t;
        g_dcWake = CreateEventW(NULL, FALSE, FALSE, NULL);
        t = CreateThread(NULL, 0, discord_thread, NULL, 0, NULL);
        if (t) CloseHandle(t);
    }
    SetEvent(g_dcWake);
}
