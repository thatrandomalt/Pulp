// Offline test of pulp.exe's updater (launcher/update.h): version compare, reading a release's JSON (only this
// repository's downloads, only with GitHub's digest), SHA-256, and the file swap with its rollback.
//   t_update.exe        offline checks -> OK
//   t_update.exe --net  also asks the real GitHub API for the latest release, downloads its client zip and checks
//                       it against GitHub's digest (no files are replaced)
#include "../../launcher/update.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static void put(const wchar_t *p, const char *s) {
    HANDLE f = CreateFileW(p, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); DWORD w;
    WriteFile(f, s, (DWORD)strlen(s), &w, NULL); CloseHandle(f);
}
static int is(const wchar_t *p, const char *s) {
    char b[64] = { 0 }; DWORD r = 0;
    HANDLE f = CreateFileW(p, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return 0;
    ReadFile(f, b, sizeof(b) - 1, &r, NULL); CloseHandle(f);
    return strcmp(b, s) == 0;
}

int main(int argc, char **argv) {
    char newer[64], same[64], hex[65];
    UpdRelease r;
    sprintf_s(same, sizeof(same), "v%u.%02u.%02u.%u", PULP_VER_Y, PULP_VER_M, PULP_VER_D, PULP_VER_N);
    sprintf_s(newer, sizeof(newer), "v%u.%02u.%02u", PULP_VER_Y, PULP_VER_M, PULP_VER_D + 1);
    CHECK(!upd_newer(same) && upd_newer(newer) && !upd_newer("v1.1.1") && upd_newer("v99.1.1") && !upd_newer("latest"));
    {   // a release's JSON (fields as GitHub sends them; an uploader object sits between name and digest)
        static const char *A = "\"name\":\"%s\",\"uploader\":{\"login\":\"x\",\"url\":\"https://api.github.com/users/x\"},"
                               "\"size\":3,\"digest\":%s,\"browser_download_url\":\"https://github.com/%s/releases/download/%s/%s\"}";
        char json[4096], a1[1024], a2[1024], d1[80], d2[80];
        sprintf_s(d1, sizeof(d1), "\"sha256:%064d\"", 1);
        sprintf_s(d2, sizeof(d2), "\"sha256:%s\"", "AB00000000000000000000000000000000000000000000000000000000000002");
        sprintf_s(a1, sizeof(a1), A, "pulp.exe", d1, PULP_UPDATE_REPO, newer, "pulp.exe");
        sprintf_s(a2, sizeof(a2), A, "pulp_engine.dll", d2, PULP_UPDATE_REPO, newer, "pulp_engine.dll");
        sprintf_s(json, sizeof(json), "{\"tag_name\":\"%s\",\"assets\":[{%s,{%s]}", newer, a1, a2);
        CHECK(upd_parse(json, &r) && !strcmp(r.tag, newer) && strstr(r.url[1], "/pulp_engine.dll") && r.sha[0][63] == '1' && !strncmp(r.sha[1], "ab00", 4));
        sprintf_s(json, sizeof(json), "{\"tag_name\":\"%s\",\"assets\":[{%s,{%s]}", same, a1, a2);
        CHECK(!upd_parse(json, &r));                                                    // not newer
        sprintf_s(a2, sizeof(a2), A, "pulp_engine.dll", "null", PULP_UPDATE_REPO, newer, "pulp_engine.dll");
        sprintf_s(json, sizeof(json), "{\"tag_name\":\"%s\",\"assets\":[{%s,{%s]}", newer, a1, a2);
        CHECK(!upd_parse(json, &r));                                                    // no digest: not installed
        sprintf_s(a2, sizeof(a2), A, "pulp_engine.dll", d2, "someone/else", newer, "pulp_engine.dll");
        sprintf_s(json, sizeof(json), "{\"tag_name\":\"%s\",\"assets\":[{%s,{%s]}", newer, a1, a2);
        CHECK(!upd_parse(json, &r));                                                    // another repository's file
        sprintf_s(json, sizeof(json), "{\"tag_name\":\"%s\",\"assets\":[{%s]}", newer, a1);
        CHECK(!upd_parse(json, &r));                                                    // only one of the two
    }
    CHECK(upd_sha256("abc", 3, hex) && !strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    {   // swap: .new in, current to .old; a locked file puts everything back
        wchar_t d[MAX_PATH], p[4][MAX_PATH], err[300];
        HANDLE lock;
        GetTempPathW(MAX_PATH, d); wcscat_s(d, MAX_PATH, L"pulp_update_test");
        CreateDirectoryW(d, NULL);
        swprintf_s(p[0], MAX_PATH, L"%s\\pulp.exe", d); swprintf_s(p[1], MAX_PATH, L"%s\\pulp_engine.dll", d);
        swprintf_s(p[2], MAX_PATH, L"%s\\pulp.exe.old", d); swprintf_s(p[3], MAX_PATH, L"%s\\pulp_engine.dll.old", d);
        put(p[0], "old exe"); put(p[1], "old dll");
        swprintf_s(err, 300, L"%s.new", p[0]); put(err, "new exe");
        swprintf_s(err, 300, L"%s.new", p[1]); put(err, "new dll");
        lock = CreateFileW(p[1], GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);   // (no FILE_SHARE_DELETE: can't be renamed)
        CHECK(!upd_swap(d, err, 300) && is(p[0], "old exe") && is(p[1], "old dll") && GetFileAttributesW(p[2]) == INVALID_FILE_ATTRIBUTES);
        CloseHandle(lock);
        swprintf_s(err, 300, L"%s.new", p[0]); put(err, "new exe");
        swprintf_s(err, 300, L"%s.new", p[1]); put(err, "new dll");
        CHECK(upd_swap(d, err, 300) && is(p[0], "new exe") && is(p[1], "new dll") && is(p[2], "old exe") && is(p[3], "old dll"));
        DeleteFileW(p[0]); DeleteFileW(p[1]); DeleteFileW(p[2]); DeleteFileW(p[3]); RemoveDirectoryW(d);
    }
    if (argc > 1 && !strcmp(argv[1], "--net")) {   // the real thing, read-only
        char *json = NULL, *zip = NULL, url[600], sha[65], tag[40];
        DWORD n = 0, zn = 0;
        CHECK(upd_get("https://api.github.com/repos/" PULP_UPDATE_REPO "/releases/latest", 1, &json, &n));
        CHECK(!upd_get("http://api.github.com/repos/" PULP_UPDATE_REPO "/releases/latest", 1, &zip, &zn));   // HTTPS only
        if (json) {
            upd_str(json, NULL, "\"tag_name\":\"", tag, sizeof(tag));
            printf("latest release %s (newer than this Pulp: %s)\n", tag, upd_newer(tag) ? "yes" : "no");
            CHECK(upd_asset(json, "pulp-client-win64.zip", url, sizeof(url), sha));
            CHECK(upd_get(url, 0, &zip, &zn) && upd_sha256(zip, zn, hex));
            printf("%s: %lu bytes\n  GitHub:     %s\n  downloaded: %s\n", url, zn, sha, hex);
            CHECK(!strcmp(hex, sha));
            {   // a download that doesn't match GitHub's SHA-256 is refused before anything is written
                wchar_t err[600], nw[MAX_PATH];
                memset(&r, 0, sizeof(r));
                strcpy_s(r.url[0], sizeof(r.url[0]), url);
                memset(r.sha[0], '0', 64);
                CHECK(!upd_install(&r, err, 600) && wcsstr(err, L"doesn't match"));
                upd_dir(nw, MAX_PATH); wcscat_s(nw, MAX_PATH, L"\\pulp.exe.new");
                CHECK(GetFileAttributesW(nw) == INVALID_FILE_ATTRIBUTES);
            }
        }
        free(json); free(zip);
    }
    printf(fails ? "FAIL (%d)\n" : "OK\n", fails);
    return fails;
}
