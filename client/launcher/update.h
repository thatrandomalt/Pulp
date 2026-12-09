// Pulp updates from GitHub releases (PULP_UPDATE_REPO).
// pulp.exe asks the GitHub API for the latest release when it starts. A version newer than this one, with
// pulp.exe and pulp_engine.dll attached, is offered. Each file is downloaded over HTTPS (redirects stay on
// HTTPS) into <name>.new next to the running ones, and its SHA-256 has to equal the digest GitHub computed when
// the file was uploaded (the API's asset "digest"); an asset without one isn't installed. Only when both match
// are the running files renamed to <name>.old (Windows allows that for a running exe and a loaded DLL) and the
// new ones put in their place; any failure puts the old ones back. The next start deletes the .old files.
// pulp.ini auto_update=0 turns the check off.
#pragma once
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../common/pulp_version.h"
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")

#define PULP_UPDATE_REPO "thatrandomalt/Pulp"
#define UPD_MAX_BYTES    (64u << 20)          // a release file bigger than this isn't one of ours
#define UPD_N            2
static const wchar_t *const UPD_FILES_W[UPD_N] = { L"pulp.exe", L"pulp_engine.dll" };
static const char *const UPD_FILES[UPD_N] = { "pulp.exe", "pulp_engine.dll" };

typedef struct {
    char tag[40];                             // "v26.12.10"
    char url[UPD_N][600];                     // browser_download_url of each file
    char sha[UPD_N][65];                      // GitHub's SHA-256 of each file (lowercase hex)
} UpdRelease;

// tag ("v26.12.10" or "v26.12.10.2") newer than this Pulp (PULP_VER_*)? A missing fourth field counts as 0.
static int upd_newer(const char *tag) {
    unsigned v[4] = { 0 }, me[4] = { PULP_VER_Y, PULP_VER_M, PULP_VER_D, PULP_VER_N };
    int i, n = sscanf_s(tag + (tag[0] == 'v' || tag[0] == 'V'), "%u.%u.%u.%u", &v[0], &v[1], &v[2], &v[3]);
    if (n < 3) return 0;
    for (i = 0; i < 4; i++) if (v[i] != me[i]) return v[i] > me[i];
    return 0;
}

// "key":"value" at or after p -> out (no escapes: GitHub's tags, URLs and digests have none). 0 if absent.
static int upd_str(const char *p, const char *end, const char *key, char *out, int cap) {
    const char *q = strstr(p, key);
    int i;
    if (!q || (end && q >= end)) return 0;
    q += strlen(key);
    for (i = 0; q[i] && q[i] != '"' && i < cap - 1; i++) out[i] = q[i];
    out[i] = 0;
    return q[i] == '"' && i > 0;
}

// One asset of a release's JSON by its exact name: its download URL (which has to be this repository's release
// download) and GitHub's SHA-256 digest. 0 if it isn't there, or has no digest.
static int upd_asset(const char *json, const char *name, char *url, int urlcap, char *sha) {
    char pat[160], prefix[200];
    const char *a, *u;
    int i;
    sprintf_s(pat, sizeof(pat), "\"name\":\"%s\"", name);
    if ((a = strstr(json, pat)) == NULL || (u = strstr(a, "\"browser_download_url\":\"")) == NULL) return 0;   // (an asset's last field)
    if (!upd_str(a, u, "\"digest\":\"sha256:", sha, 65) || strlen(sha) != 64) return 0;
    for (i = 0; i < 64; i++) { if (!isxdigit((unsigned char)sha[i])) return 0; sha[i] = (char)tolower((unsigned char)sha[i]); }
    if (!upd_str(u, NULL, "\"browser_download_url\":\"", url, urlcap)) return 0;
    sprintf_s(prefix, sizeof(prefix), "https://github.com/%s/releases/download/", PULP_UPDATE_REPO);
    return strncmp(url, prefix, strlen(prefix)) == 0;
}

// The latest release's JSON -> r. 1 = newer than this Pulp, with both files and their digests.
static int upd_parse(const char *json, UpdRelease *r) {
    int i;
    memset(r, 0, sizeof(*r));
    if (!upd_str(json, NULL, "\"tag_name\":\"", r->tag, sizeof(r->tag)) || !upd_newer(r->tag)) return 0;
    for (i = 0; i < UPD_N; i++) if (!upd_asset(json, UPD_FILES[i], r->url[i], sizeof(r->url[i]), r->sha[i])) return 0;
    return 1;
}

// GET an https URL (WinHTTP follows redirects, never from HTTPS to HTTP) -> malloc'd body (+ a 0), its length.
static int upd_get(const char *url, int api, char **body, DWORD *len) {
    wchar_t w[1024], host[256], path[1024];
    URL_COMPONENTS uc;
    HINTERNET ses = NULL, con = NULL, req = NULL;
    DWORD code = 0, sz = sizeof(code), got = 0, cap = 1 << 16, pol = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    char *b = NULL;
    int ok = 0;
    *body = NULL; *len = 0;
    if (!MultiByteToWideChar(CP_UTF8, 0, url, -1, w, 1024)) return 0;
    memset(&uc, 0, sizeof(uc)); uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host; uc.dwHostNameLength = 256; uc.lpszUrlPath = path; uc.dwUrlPathLength = 1024;
    if (!WinHttpCrackUrl(w, 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) return 0;
    if ((ses = WinHttpOpen(L"Pulp/" PULP_VERSION_W, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0)) == NULL) return 0;
    WinHttpSetTimeouts(ses, 10000, 10000, 15000, 30000);
    WinHttpSetOption(ses, WINHTTP_OPTION_REDIRECT_POLICY, &pol, sizeof(pol));
    if ((con = WinHttpConnect(ses, host, uc.nPort, 0)) != NULL &&
        (req = WinHttpOpenRequest(con, L"GET", path, NULL, NULL, NULL, WINHTTP_FLAG_SECURE)) != NULL &&
        (!api || WinHttpAddRequestHeaders(req, L"Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28",
                                          (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD)) &&
        WinHttpSendRequest(req, NULL, 0, NULL, 0, 0, 0) && WinHttpReceiveResponse(req, NULL) &&
        WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &sz, NULL) && code == 200) {
        b = (char *)malloc(cap + 1);
        for (;;) {
            if (!b) break;
            if (*len == cap) {
                char *nb = cap >= UPD_MAX_BYTES ? NULL : (char *)realloc(b, (size_t)cap * 2 + 1);
                if (!nb) break;
                b = nb; cap *= 2;
            }
            if (!WinHttpReadData(req, b + *len, cap - *len, &got)) break;
            if (!got) { ok = 1; break; }
            *len += got;
        }
    }
    if (req) WinHttpCloseHandle(req);
    if (con) WinHttpCloseHandle(con);
    WinHttpCloseHandle(ses);
    if (!ok) { free(b); *len = 0; return 0; }
    b[*len] = 0;
    *body = b;
    return 1;
}

static int upd_sha256(const void *p, DWORD n, char hex[65]) {
    BCRYPT_ALG_HANDLE alg = NULL;
    unsigned char d[32];
    int i, ok;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) != 0) return 0;
    ok = BCryptHash(alg, NULL, 0, (PUCHAR)p, n, d, 32) == 0;
    BCryptCloseAlgorithmProvider(alg, 0);
    for (i = 0; ok && i < 32; i++) sprintf_s(hex + i * 2, 3, "%02x", d[i]);
    return ok;
}

// Is there a newer Pulp? (The GitHub API; runs on a worker thread.)
static int upd_check(UpdRelease *r) {
    char *json;
    DWORD n;
    int ok;
    if (!upd_get("https://api.github.com/repos/" PULP_UPDATE_REPO "/releases/latest", 1, &json, &n)) return 0;
    ok = upd_parse(json, r);
    free(json);
    return ok;
}

static void upd_dir(wchar_t *dir, int cap) {                // the folder pulp.exe runs from
    wchar_t *s;
    GetModuleFileNameW(NULL, dir, cap);
    if ((s = wcsrchr(dir, L'\\')) != NULL) *s = 0;
}

// dir's <file>.new become <file>, the current ones <file>.old; a failure puts everything back. 1 = done.
static int upd_swap(const wchar_t *dir, wchar_t *err, int cap) {
    wchar_t cur[UPD_N][MAX_PATH], nw[UPD_N][MAX_PATH], old[UPD_N][MAX_PATH];
    int i, moved[UPD_N] = { 0 }, placed[UPD_N] = { 0 }, ok = 1;
    for (i = 0; i < UPD_N; i++) {
        swprintf_s(cur[i], MAX_PATH, L"%s\\%s", dir, UPD_FILES_W[i]);
        swprintf_s(nw[i], MAX_PATH, L"%s.new", cur[i]);
        swprintf_s(old[i], MAX_PATH, L"%s.old", cur[i]);
    }
    for (i = 0; ok && i < UPD_N; i++) {
        moved[i] = MoveFileExW(cur[i], old[i], MOVEFILE_REPLACE_EXISTING);
        if (!moved[i] && GetLastError() != ERROR_FILE_NOT_FOUND) ok = 0;
        else if (!(placed[i] = MoveFileExW(nw[i], cur[i], 0))) ok = 0;
        if (!ok) swprintf_s(err, cap, L"Couldn't replace %s (error %lu).", UPD_FILES_W[i], GetLastError());
    }
    if (!ok)
        for (i = UPD_N - 1; i >= 0; i--) {
            if (placed[i]) MoveFileExW(cur[i], nw[i], MOVEFILE_REPLACE_EXISTING);
            if (moved[i]) MoveFileExW(old[i], cur[i], MOVEFILE_REPLACE_EXISTING);
        }
    for (i = 0; i < UPD_N; i++) DeleteFileW(nw[i]);
    return ok;
}

// Download both files, check each against GitHub's SHA-256, then swap them in. 1 = done: start the new pulp.exe.
static int upd_install(const UpdRelease *r, wchar_t *err, int cap) {
    wchar_t dir[MAX_PATH], nw[MAX_PATH];
    char got[65];
    int i;
    upd_dir(dir, MAX_PATH);
    for (i = 0; i < UPD_N; i++) {
        char *b;
        DWORD n, wr = 0;
        HANDLE f;
        int ok;
        if (!upd_get(r->url[i], 0, &b, &n)) { swprintf_s(err, cap, L"Couldn't download %s from GitHub.", UPD_FILES_W[i]); return 0; }
        if (!upd_sha256(b, n, got) || strcmp(got, r->sha[i]) != 0) {
            swprintf_s(err, cap, L"The downloaded %s doesn't match GitHub's SHA-256 for it, so it wasn't installed.\n\n"
                       L"GitHub: %S\nDownloaded: %S", UPD_FILES_W[i], r->sha[i], got);
            free(b);
            return 0;
        }
        swprintf_s(nw, MAX_PATH, L"%s\\%s.new", dir, UPD_FILES_W[i]);
        f = CreateFileW(nw, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        ok = f != INVALID_HANDLE_VALUE && WriteFile(f, b, n, &wr, NULL) && wr == n;
        if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
        free(b);
        if (!ok) { swprintf_s(err, cap, L"Couldn't write %s next to pulp.exe (is its folder read-only?).", nw); DeleteFileW(nw); return 0; }
    }
    return upd_swap(dir, err, cap);
}

// At start: the files the last update replaced (they may still be in use for a moment: then next time).
static void upd_cleanup(void) {
    wchar_t dir[MAX_PATH], p[MAX_PATH];
    int i;
    upd_dir(dir, MAX_PATH);
    for (i = 0; i < UPD_N; i++) {
        swprintf_s(p, MAX_PATH, L"%s\\%s.old", dir, UPD_FILES_W[i]); DeleteFileW(p);
        swprintf_s(p, MAX_PATH, L"%s\\%s.new", dir, UPD_FILES_W[i]); DeleteFileW(p);
    }
}
