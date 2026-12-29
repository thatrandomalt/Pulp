# Pulp client

`pulp.exe` (launcher) + `pulp_engine.dll` (engine loaded into FL Studio). See the
[main README](../README.md) for what it does and [the guide](../GUIDE.md) for the details.

## Build
Requires Visual Studio 2022 Build Tools with the C++ workload.
```bat
build.bat
```
Output: `out\pulp.exe`, `out\pulp_engine.dll`. Keep the two files in the same folder.
If the Build Tools are installed somewhere else, change `VCVARS` at the top of `build.bat`.

## Releases
For the updater (`launcher/update.h`), the tag is `v` + the version in
`common/pulp_version.h` (`v26.12.10`, `v26.12.10.2`), and besides `pulp-client-win64.zip` the release
has `pulp.exe` and `pulp_engine.dll` attached as files of their own. The updater installs only those two,
and only with the SHA-256 digest GitHub shows for each.

## Developer shortcuts
These environment variables are read by the engine (for tests and two FLs on one PC):

| Variable | Effect |
|---|---|
| `PULP_AUTOCONNECT=<url>` | connect at startup (with `PULP_PASSWORD=<pw>`) |
| `PULP_NAME=<name>` | override the name from `pulp.ini` (e.g. to run two FLs on one PC) |
| `PULP_ROOM=<room>` | use another room on the same server (default `PULP`), with `PULP_ROOM_PASSWORD=<pw>` if it has a password |
| `PULP_NOTES_MODE=merge` | if this FL creates the room, it merges notes |
| `PULP_SAMPLE_NOLOCAL=1` | never use a local copy of a received sample, always download it (to test sample transfer on one PC) |

With `PULP_AUTOCONNECT` set, `pulp.exe` skips its window and starts FL connected right away.
`client\restart_test.ps1 [-Url localhost:8080] [-Password ...]` uses that: it closes all FL instances,
rebuilds, and starts two of them ("A" as leader, "B" as member) connected to a server, which is handy
for testing sync on one machine.

## Files
| File | What |
|---|---|
| `launcher/pulp.c`, `pulp.rc`, `pulp.ico` | the launcher: first-run setup window (FL folder + name, validated), main window (join a session / host one; stays open with FL's status and log, Connect / Disconnect, popups for the engine's alerts, song name, plugin lock time, backups, projects folder), crash and hang reports for its FL, starts FL suspended, loads the engine, resumes. `PULP_AUTOCONNECT` in its environment skips the window (dev loop) |
| `launcher/update.h` | the updater: asks GitHub for the latest release at start, offers a newer one, downloads `pulp.exe` and `pulp_engine.dll` over HTTPS, checks each against GitHub's SHA-256 digest, swaps them in (old ones back on any failure) and restarts |
| `launcher/discord.h` | the Discord status, over the Discord app's local pipe; the application ID is `PULP_DISCORD_APP` at its top |
| `launcher/host.c`, `host.h` | the built-in server behind "Host a session": the same protocol as `server/` (WebSocket relay, locks, sample store over HTTP) in C, dual-stack IPv6/IPv4, UPnP port mapping (NATUPnP COM) |
| `engine/pulp_engine.c`, `pulp_engine.rc` | the engine: polls FL's state, sends and applies edits on FL's main thread, locks, sample transfer (WinHTTP, SHA-256 via BCrypt), WinHTTP WebSocket client, status / log / Connect for pulp.exe's window (WM_COPYDATA, "Pulp window link"); draws nothing into FL but other people's mouse arrows |
| `common/pulp_config.h` | `%APPDATA%\Pulp\pulp.ini` read/write (settings listed at its top), name sanitizing, DPAPI-encrypted password, the Pulp window link's message kinds |
| `common/pulp_zip.h` | plain .zip writer (stored files): song zips, backups, crash reports |
| `common/pulp_res.h` | dialog resource IDs |
| `restart_test.ps1` | dev loop: close FL, rebuild, start leader "A" and member "B" connected to a server (`-Minimized`, `-NoLocalB`) |
| `gen_icon.py` | regenerates `launcher/pulp.ico` and FL's startup splash from `../art` (needs Pillow) |
| `dev/` | reverse-engineering notes and test tools (not built or shipped), see [dev/README.md](dev/README.md) |

## FL build dependency
The engine calls FL's internal functions and reads its data at addresses it finds by signature when FL
starts (`engine/fl_addrs.h`, one table for **FL Studio 26.1.7.5654** and **26.2.1.5875 to 26.2.3.5893**; the VAs there are
26.1.7.5654's, `PULP_FL_BUILD` in `common/pulp_config.h`, the oldest supported build). Struct offsets that
moved in 26.2 are picked by FL's version or read from its code (`g_lay` in `engine/pulp_engine.c`). A build whose signatures or
sanity checks fail runs with sync off. Supporting another build: `dev/FL2026-internals.md`, section 8.
