# Pulp guide

What each part of Pulp does. To get started, see the [README](README.md#quick-start).

- **Working together:** [What's synced](#whats-synced) · [Editing at the same time](#editing-at-the-same-time) ·
  [Sync options](#sync-options) · [Who's where](#whos-where) · [Discord status](#discord-status)
- **Sessions:** [Pulp's window](#pulps-window) · [Leader and members](#leader-and-members) · [Hosting](#hosting) · [Rooms](#rooms) ·
  [Host controls](#host-controls) · [FL Studio versions](#fl-studio-versions)
- **Files:** [Samples](#samples) · [The shared folder](#the-shared-folder) ·
  [Backups and crash reports](#backups-and-crash-reports) · [Where Pulp keeps things](#where-pulp-keeps-things)
- **Other:** [Updates](#updates) · [Coming from flim](#coming-from-flim) · [Troubleshooting](#troubleshooting)

## What's synced
| Synced | Not yet |
|---|---|
| Channel volume / pan / on-off / mixer routing, filter, pitch, portamento, gate, swing, time offset, delay and arp settings | Samples inside plugins that store them compressed or encrypted (Kontakt, ...) |
| Every plugin parameter (generators and effects, FL's own and third-party VSTs) | |
| Full plugin state (presets, wavetables, samples loaded inside a VST, ...), checked as soon as you stop working in the plugin's window | |
| Tempo, swing and main pitch (the main volume is each person's own, unless the session turns it on: [Sync options](#sync-options)) | |
| Mixer volume / pan / stereo separation / mute / built-in EQ; each effect slot's on/off and mix level (all 25 slots of FL Studio 26.2) | |
| Mixer track names, colors and routing (sends on/off and send levels) | |
| Inserting, deleting, trimming and moving mixer tracks (routing and automation follow the track) | |
| Effect slots: adding, deleting and dragging them around (FL Studio 26.2; in 26.1 an effect moved up or down reloads on the other side). A new track gets as many slots on everyone's side as in the FL that made it | |
| Adding (anywhere in the list, cloning too), deleting and reordering channels; channel names and colors; your own names for piano roll keys (right-click a key > Rename) | |
| Adding, replacing and removing mixer effects | |
| Notes in every pattern; pattern names, colors and length (so new patterns too) | |
| Inserting, cloning, deleting and splitting patterns (later patterns move along) | |
| Playlist clips, with their own pan, pitch, gain and stretch | |
| Playlist tracks: names, colors, icons, mutes and mute lock, lock to content, grouping. Track heights and which groups are collapsed stay each person's own | |
| Arrangements: adding, cloning, deleting and renaming them (everyone stays on their own arrangement and pattern, also when the leader's project is loaded again) | |
| Playlist markers (including time signature markers); the project's time signature | |
| Time signatures of single patterns (pattern menu) and piano roll markers | |
| Automation clips, with their links to what they automate (made, cloned, added or removed in the session too), and the links of internal controllers (Peak, Formula...) | |
| Sample files used by channels, audio clips and plugins like FPC, and other files plugins load, such as SF2 Player's soundfont (see [Samples](#samples)) | |
| Opening or loading a project (the leader's project is sent to everyone) | |
| Which window everyone is working in, where their mouse is and what they have selected in the piano roll and playlist (see [Who's where](#whos-where)) | |

## Editing at the same time
Everyone can edit at once. Notes and playlist clips sync about 0.25 s after you stop moving them, one channel or one
playlist track at a time, so two people can write drums and bass in the same pattern.

**Locks.** While you tweak a mixer knob, change a plugin, edit one channel's notes in a pattern or edit a playlist
track, that part is yours. If someone else touches it, their change is undone and FL's hint bar says who has it
(*"Channel 'Kick' in pattern 3 is being edited by Alex"*). Each knob of a plugin has its own lock; a preset change or
loading the plugin's whole state locks all of it. A lock ends about 0.6 s after your last change to a knob, 2 s for
notes or a playlist track, and 10 s for a whole plugin (1–10 s, *Keep a plugin I change locked to me for … s* in
**Sync options...**).

**Lock or merge for notes.** Whoever hosts, or creates a [room](#rooms), picks what happens when two people edit the
same channel in the same pattern. **Lock** is the default. **Merge** has no lock on notes and keeps both people's
edits. If you both drag the same note at the same moment, you end up with two notes, and an edit made in the same
instant as someone adding or removing a channel or pattern can be lost.

**When two songs differ.** Names, colors, routing, markers and the time signature have no locks: if two people change
the same one at once, the leader's change wins. When nobody has changed anything for a few seconds, each FL compares a
fingerprint of the song with the leader's, and one that differs twice in a row loads the leader's project again (at
most every 2 minutes). The same happens right away if the channel lists end up different. Plugin changes of yours that
hadn't reached the leader yet are put back after such a load and sent to everyone.

**What isn't an edit.** Values that move by themselves (automation, a Patcher preset's own modulation, controllers
linked inside FL) move the same way on every PC, so Pulp only syncs a change made while someone is using FL (a
click, a key or a MIDI controller in the last 1.5 s). A knob that automation drives syncs only when someone moves it by
hand while the song is stopped.

**Playing is yours.** Pulp never starts or stops anyone's FL.

**Solo is yours,** for mixer tracks, channels and playlist tracks. When you unsolo, you get back the mutes everyone
shares, including any that changed meanwhile. A song saved while soloed opens soloed only for whoever opens it.

**Staying out of your way.** Someone else's plugin changes load without opening the plugin's window, and they wait while
you hold a mouse button, have a menu or dialog open, or FL is loading. Nothing the others do changes which pattern
you're on or which channels you have selected.

## Sync options
**Sync options...** in Pulp's window has everything about what syncs:
- **Also sync:** *Main volume*, *Solo* (mixer tracks and the channel rack) and *Follow the leader's pattern
  and arrangement* are off unless the session turns them on. The **Session** column is the leader's choice
  and goes to everyone (while you lead, you set it; it's also what you'll give everyone when you lead a
  session). Untick **On my FL** to keep one to yourself anyway.
- **Keep on this FL only:** tick mixer tracks or channels that should stay yours, say a reference track or
  your own monitoring insert. Nothing about them goes out (knobs, mute, name, color, routing, their
  plugins) and the others' changes to them aren't applied on your FL. The others keep syncing them among
  themselves. Unticking one loads the session's project again, so it matches everyone's. The list is for
  this FL session; after a project load a ticked track or channel is found again by its name. (If your FL
  loads the leader's project again while one is ticked, its plugins stay yours; its knobs and name become
  the leader's.)
- *Keep a plugin I change locked to me for … s* (see [locks](#editing-at-the-same-time)).

## Who's where
The status in Pulp's window shows the window each other person last clicked or typed in,
e.g. `Connected to pulp.example.com · leader · 2 people · Alex: Piano roll - Kick · Pattern 3`.

When someone's mouse is over the piano roll or the playlist, you see a small arrow with their name at
the same spot in yours (the same note and bar, whatever your zoom or scroll), as long as you are looking
at the same pattern or arrangement. The notes and playlist clips someone has selected show as outlines in
their arrow's colour (in the same pattern or arrangement, up to 256 each).

**What others just changed glows in their colour** and fades out over 1.5 seconds: notes in the piano roll, clips
in the playlist, and for a knob, the window it's in (the plugin's window if it's open, otherwise the channel rack
or the mixer). Arrows, outlines and glows can't be clicked and never get in your way. To hide them, untick
*Show the others' mouse cursors in FL* in Pulp's **Settings...**.

## Discord status
While you're in a session, your Discord profile shows *In an FL Studio session* (or *Hosting an FL Studio session*), how
many others are in it and for how long. Nobody's name, no address and no password go out. Pulp talks only to the Discord
app on your PC. To turn it off, untick *Show on Discord that I'm in a session* in Pulp's **Settings...**.

To show the song too, tick *...with the song's name and tempo* there: your profile then says, for example,
*My Song · 140 BPM*. It's off unless you turn it on, and each person chooses for their own profile. The name is the
project's file name, cut to 60 characters. An untitled project shows only its tempo.

## Pulp's window
Pulp's window stays open next to FL. Its **Session** panel shows the status, green once connected
(`Connected to 203.0.113.7:8080 · member · 2 people · Alex: Mixer`), and a log of what happened:
people joining, the project arriving and being zipped, samples uploading and downloading. You can
select and copy from the log. **Detailed log** (in **Settings...**) adds every change sent and received, and every 30 s a
summary of the song (two people's summaries differ where their songs do). **Export log...** saves
what a bug report needs as one zip. **Resync from host...** (after a warning) loads the session
leader's project again if your song seems out of step (your plugin changes that haven't reached the
others yet are kept, as above; other changes of yours from the last second or so may be lost). Clicked
by the leader, it sends everyone the leader's project. **Sync options...** is next to it.

While FL runs, the **Join** button is **Disconnect** / **Connect**. You can close
Pulp's window (FL keeps going) and open it again later: it finds your FL. *Open FL without
connecting* starts FL offline. With **Attach to FL automatically** unticked (**Settings...**),
Pulp doesn't take a running FL by itself: **Join** lists the FL Studio processes that are running
(and whether Pulp is in them already) plus *Open a new FL Studio*, and uses the one you pick.

When you're done using Pulp, restart FL Studio before working on your own: Pulp stays loaded in it
until then, and some strange behavior can be left over. Pulp reminds you when you close its window
while FL is still open.

The name for a new song, your FL folder, backups, the projects folder, cursors, the Discord status and the detailed log
are in **Settings...**. UPnP, max people, the leader's people controls and note merging are in **Host options...**. Changes
apply right away, except UPnP and merging (the next time you host) and your name (the next connect).

## Leader and members
- A session hosted with Pulp is **one session** ([rooms](#rooms) are the way to have several on a dedicated
  server). The **first person to connect is the leader**: their FL holds the
  project that people who join get. (The leader doesn't have to be the PC that hosts the server.)
- Each song has **its own folder** in your projects folder (`Documents\Pulp\Projects\` unless you pick
  another with **Change projects folder...** in Pulp's **Settings...**; **Projects folder** opens it): `Projects\MySong\` holds
  the session copies (`MySong_pulp_1012_2130.flp`), the samples you received for it, a zip of each copy
  and `Backups\`.
- Anyone who joins later is a **member** and gets the leader's current project with every sample it uses,
  stored in that song's folder; FL opens it by itself. Once the samples have arrived, it's also zipped
  to `MySong_pulp_1012_2130.zip` next to it: a portable copy of the project as it was when you joined.
  Samples added later in the session go into the same folder, and **Ctrl+S** saves your copy there.
- **Song name:** if you lead with a new, untitled project, type a name in *Name for a new song* in Pulp's **Settings...** and
  Pulp saves the project as `Projects\<name>\<name>.flp` (FL's title and Ctrl+S use it), so the folder
  and everyone's copies get that name instead of "untitled".
- When the leader opens another project, it is sent to everyone. Your original `.flp` files are never
  saved over: Pulp always works on `*_pulp_MMDD_hhmm.flp` copies. A **zipped project** (FL unpacks it to
  a temporary folder it deletes later) is moved into its song folder first, samples included, and
  reopened from there, so nothing goes missing after a restart.
- **If the leader leaves, the session goes on:** whoever has been in it longest becomes the leader, and
  everyone gets a popup saying who leads now. If the PC hosting the server stops (or the connection
  drops), a popup tells you you're no longer in the session; your FL keeps the project as it is.
- **While the leader saves** (Ctrl+S, Save as, autosave), nobody else can change the project: clicks and
  key presses wait, and a small *"Alex is saving the project"* popup shows until the save is done.
- **While your FL loads the leader's project** (when you join, or when two people changed the same
  channels or tracks in the same instant and your FL catches up), clicks and key presses wait the same
  way for the second or two it takes, so nothing you do then gets lost. FL's own dialogs still work.
- **If the leader's FL stops responding** for 30 s (some plugins take a while to load, so not sooner),
  everyone else gets a popup suggesting they save their own copy.

## Hosting
The host is built into `pulp.exe`, nothing else to install. What to give the others:
- **Same network:** the address Pulp shows, e.g. `ws://192.168.1.20:8080`.
- **Over the internet:** leave *Open the port on my router automatically (UPnP)* ticked in **Host
  options...** (works if your router allows UPnP), or forward the TCP port to this PC in your router, and give them
  `ws://<your-public-IP>:8080`. If the address Pulp shows is already public (not `192.168.…`, `10.…`
  or `172.16–31.…`), nothing needs forwarding.
- **Tailscale (or another VPN) on both machines:** give them `ws://<this PC's Tailscale IP>:8080`, e.g.
  `ws://100.64.1.2:8080`. Nothing to forward, and it works from anywhere.
- The first time you host, Windows Firewall asks whether Pulp may use the network: allow it, on public
  networks too if your connection is marked public.
- The hosting PC's window can manage the people in the session (see [Host controls](#host-controls)).
  If this PC only hosts (*Also open FL on this PC and join* unticked), tick *Let the session leader use
  the people controls too* in **Host options...** to let the leader do it from their own Pulp window as well.
- **Host options...** also has *Max people* and whether notes lock or merge.
- For a server that runs without anyone's FL (an always-on PC or a cloud machine), see
  [server/README.md](server/README.md).

What to type as the server address:

| You type | Means |
|---|---|
| `localhost:8080` | a server on your own PC (plain `ws://`) |
| `ws://192.168.1.20:8080` | a server elsewhere on your LAN |
| `ws://203.0.113.7:8080` | a server over the internet, unencrypted |
| `wss://pulp.example.com` | a server behind HTTPS (encrypted, port 443) |
| `pulp.example.com` | same thing: a bare host name means `wss://`, port 443 |

## Rooms
A [dedicated server](server/README.md) can hold several separate sessions, called rooms. (A session hosted with Pulp's
**Host a session** has just one, so it has no room list: everyone clicks **Join**.)
1. Enter the server's address, and its password if it has one, then click **Rooms...** instead of **Join**.
2. Pick a room from the list, which shows how many people are in each and which have a password, and
   click **Join**. Or type a new name (letters, digits, `-` and `_`), choose whether it
   [merges notes](#editing-at-the-same-time), and click **Create room**.

There are two kinds of password. The **server password** (`PULP_PASSWORD`, optional) is needed to see the
list or get into any room. A **room password** (optional) is set by whoever creates the room, and is needed
to join it. Anyone who can see the list sees every room's name and number of people, so keep names you
don't want known off a public server.

A room ends when its last person leaves, along with its password. **Join** and **Connect** go back to the
room you picked for as long as the address stays the same and Pulp's window stays open. Otherwise they use
the server's default room, `PULP`, which is also where older pulps land. Picking a room while connected
leaves the session you're in, even if the new room then refuses you (a wrong password, say).

## Host controls
*People in the session* in Pulp's window lists everyone (the leader, who is sync-only, who was removed).
Right-click someone in it for the host controls. The PC hosting with Pulp's built-in server can use them on
anyone. The session leader can use them too when the host allows it (*Let the session leader use the people
controls too* in **Host options...**, only when the hosting PC doesn't join itself), and always on a
[dedicated server](server/README.md), which has no host window.
- **Make leader...** (asks first): that person's FL holds the project from now on, and people who join get
  it from them. Nobody reloads: everyone already has the same project. Both get a popup.
- **Sync-only** / **Back to normal**: a sync-only person still gets everything the others do (and can load
  the leader's project with *Resync from host*), but nothing they do in FL reaches anyone: the server drops
  it, and their Pulp doesn't send it either. Their status says *sync-only*. Changes they make meanwhile
  stay in their FL; switched back, their FL loads the leader's project once so it matches again. It sticks
  if they reconnect. The leader can't be sync-only (make someone else the leader first).
- **Remove...** (asks first): their FL is disconnected with a popup saying who removed them, and they
  can't join this session again (same id or same name) until **Let back in**, or until the session ends.
- **Ban IP...** (asks first): like Remove, and nobody from their internet address (or with their name) can
  join any session on that server until **Let back in**, or until the server stops. People sharing that
  connection are shut out too. The address itself is never shown to the leader.

## FL Studio versions

| | Version |
|---|---|
| **Oldest supported** | **26.1.7** (build 26.1.7.5654) |
| Newest tested | 26.2.3 (build 26.2.3.5893) |

The engine finds FL's internal functions by searching FL's code when it starts, so small FL updates
usually work without a Pulp update. If an FL update changed something Pulp can't find, FL runs normally
but sync is off, and Pulp's window says so.

People in one session can have different FL versions. The host's (session leader's) version decides:
- **Same version, different build** (e.g. 26.2.1.5870 and 26.2.1.5875): works as usual.
- **Your FL is older than the host's** (e.g. you have 26.1.7 and the host has 26.2.1): Pulp tells you
  the host's version and that you need to update FL Studio, and doesn't join.
- **Your FL is newer than the host's:** you join, and a warning tells you the host's version: features

## Samples
The samples your channels, audio clips and sample-based plugins use are sent along automatically,
both when the leader's project is sent and when someone loads a new sample during the session.
- Each file is uploaded to the server **once**; the others download only the files they don't already
  have, and their copy of the project points at the result. Received samples go into the song's folder
  (one you already have is hard-linked there, or copied from another drive), the leader's too.
- Nobody waits for a transfer: the change that uses a sample (a new audio clip, a sample dropped on a
  channel, the leader's project) arrives right away, and the upload and download happen in the
  background. Until a WAV, AIFF, MP3, FLAC or OGG sample has arrived, the others get a **silent placeholder** with the
  same name and about the same length, so the audio clip or channel is already there and the arrangement
  keeps its shape; when the download finishes, the real sound replaces it by itself. Pulp's window
  shows *"Uploading samples: 12.3 / 40.0 MB"* / *"Downloading samples: … (placeholders until done)"*.
- Other formats (and an MP3, FLAC or OGG file whose length Pulp can't read) can't have a placeholder: a
  change that uses one waits until that file has downloaded (your other edits still go out right away).
- **If more than 50 MB would have to be uploaded at once, Pulp asks first** (before anything is sent) and shows the exact amount,
  e.g. *"Sending them uploads 60.6 MB (63,504,132 bytes). Send them now?"*. **No** leaves those samples
  out (they will be missing for the others) and Pulp won't ask about them again until FL restarts.
- Samples in FL's factory content are never sent: every FL installation has them.
- Files inside plugin states are found too: in FPC (and other newer Image-Line plugins that store
  them the same way), and as file paths in any other plugin's state (SF2 Player's soundfont, Slicer,
  Serum's own samples...), whatever the file type. Programs and plugin files (`.dll`, `.vst3`, ...) are
  never sent. For the latter, the receiving copy points at a link to the downloaded file whose path has
  exactly the length of the original (so the plugin's data stays valid): in a subfolder of the song
  folder when that fits, else under the shorter `Documents\Pulp\samples\`. If no such path fits and the
  plugin stores the path's length (SF2 Player), it points at the downloaded file itself. When the real file arrives, the plugin is loaded
  again with the state it was sent (not the one it made of the silent placeholder, so Slicer's slices
  stay right). Plugins that compress or encrypt their state (Serum 2, Kontakt, ...) don't show their
  files to Pulp: load those plugins' samples from the shared folder (below).

## The shared folder
**Shared folder** in Pulp's **Settings...** opens `C:\Users\Public\Documents\Pulp\Shared`: the same path on every
PC. Whatever is in it, everyone in the session gets, at that same path. So a sample any plugin loads
from there (Serum 2, Kontakt, a sampler, a wavetable, an impulse response) is found on everyone's PC,
because the plugin's own saved path is right everywhere; Pulp doesn't need to understand the plugin.
- Put files in (copy, drag, unzip, subfolders are fine), then load them in the plugin from there. Tip:
  add the folder to FL's browser (Options > File settings > Browser extra search folders).
- Changes reach the others within a few seconds: a new file, or a new version of one (yours replaces
  theirs, whatever the file's date says). If two people change the same file at once, one version wins
  for everyone, and a version that only you had is kept in `C:\Users\Public\Documents\Pulp\Shared
  backups\` (30 days, then the Recycle Bin).
- Deleting a file only deletes your copy, and it stays deleted for you (a newer version from someone
  brings it back). Renaming one sends the new name; the old one stays with the others.
- Files that are still being copied or downloaded wait until they're finished. Programs, scripts,
  shortcuts and plugin files are never shared; files over 2000 MB and links (junctions) in the folder
  aren't either (Pulp's window says so). Pulp downloads only while there's at least 2 GB free.
- A plugin loaded before its file arrived: plugins that store plain paths (FL's samplers, SF2 Player,
  many VSTs) are loaded again by themselves; Serum 2, Kontakt and others need the preset reloaded or the
  sample picked again.

## Backups and crash reports
- **Backups:** *Back up the project every [10] min* (**Settings...**, on by default) saves a zip of the project and every
  sample it uses into the song folder's `Backups\` whenever it changed; the newest 20 per song are kept.
- **Crash reports:** if FL crashes, Pulp's window logs it and saves
  `Documents\Pulp\Crash reports\FL crash <date time>.zip`: FL's crash log and startup log from that run,
  Pulp's log for that FL (it lists the plugins FL had loaded, with their versions) and a small memory dump of the
  moment FL crashed. Pulp's window has to be open for the dump and the report.
- **Hang reports:** if FL doesn't respond for 8 s, Pulp saves `FL hang <date time>.zip` there: a small
  dump with what every thread was doing, which is what's needed to find a freeze. FL may still recover.
  If FL is then closed while not responding, `FL not responding <date time>.zip` has the dump too, and
  Pulp's log names the step FL was stuck in and where (the `STUCK` lines).
- **Crash reports** in Pulp's **Settings...** opens the folder. Send the zip to whoever helps you with Pulp.

## Where Pulp keeps things
| What | Where |
|---|---|
| Settings (FL folder, name, last address, host port, passwords if "Remember" is ticked or you host) | `%APPDATA%\Pulp\pulp.ini`. Passwords are encrypted for your Windows user (DPAPI). |
| Log | `%TEMP%\pulp_engine.log` |
| Exported logs (**Export log...**: the log for this FL, Pulp's window and host logs, versions and settings, no passwords) | `Documents\Pulp\Logs\` |
| Songs: session copies, received samples, zips, backups | `Documents\Pulp\Projects\<song>\` (or the projects folder you picked) |
| Same-length links for plugins that store sample paths, when the song folder's path is too long (safe to delete when no session is running) | `Documents\Pulp\samples\` |
| Crash and hang reports | `Documents\Pulp\Crash reports\` |
| The shared folder, its backups, and what Pulp knows about its files (versions, deletions) | `C:\Users\Public\Documents\Pulp\Shared\`, `...\Pulp\Shared backups\`, `%APPDATA%\Pulp\shared-*.tsv` |
| The built-in host's sample store (a cache, safe to delete when not hosting) | `%LOCALAPPDATA%\Pulp\host-samples\` |
| Pulp's scratch files (plugin states on their way) | `%TEMP%\Pulp\` |

**Clear cache...** (in **Settings...**) deletes the three caches above (`samples`, `host-samples`,
`%TEMP%\Pulp`) after showing their size and asking. It won't run while FL Studio is open or you're
hosting, and never touches songs, backups, the shared folder or settings.

## Updates
When Pulp's window opens, Pulp asks GitHub whether a newer release is out. If one is, it asks whether to
update. **Yes** downloads the new `pulp.exe` and `pulp_engine.dll` over HTTPS and checks each one against
the SHA-256 that GitHub computed when the file was uploaded. Only if both match does Pulp put them in place
of the old ones and start again. If anything fails, the old files stay. While FL Studio (with Pulp in it)
is open or you're hosting, Pulp only notes the new version in its log: close FL, stop hosting and start
Pulp again to update. Everyone in a session needs the same Pulp, so update before joining. To turn the
check off, put `auto_update=0` under `[Pulp]` in `%APPDATA%\Pulp\pulp.ini`.

## Coming from flim
- Pulp's first start copies your flim settings (`%APPDATA%\flim\flim.ini`): FL folder, name, servers,
  remembered passwords and the rest. flim's file is left as it was.
- New songs go to `Documents\Pulp\Projects`. Your flim songs stay in `Documents\flim\Projects`; open them
  from there, or pick that folder with **Change projects folder...** (Settings) to keep using it.
- The shared folder moves to `C:\Users\Public\Documents\Pulp\Shared`. Move your files over if you used it.
- Everyone in a session needs Pulp, and a dedicated server needs this version's `server` code: Pulp and flim
  don't connect to each other.

## Troubleshooting
- **"Sync is off: Pulp doesn't know this FL Studio (X) yet"**: an FL update changed something Pulp
  relies on. FL works normally, but nothing is shared; a Pulp update for that FL version is needed.
  See [FL Studio versions](#fl-studio-versions).
- **"Can't connect: server not found"** or **"nothing answers at that address"**: check the address, that
  the server is running, and (over the internet) that the port is forwarded. If you host, check that
  Windows Firewall lets Pulp in (see [Hosting](#hosting)).
- **"Can't connect: secure connection failed"**: you typed a bare host name or `wss://`, but the server
  speaks plain WebSocket. Use `ws://host:8080`.
- **"Can't connect: not a Pulp server (HTTP …)"**: something answered at that address, but it isn't
  pulp-server.
- **"Wrong password"**: ask whoever runs the server. The password is the server's `PULP_PASSWORD`.
- **"Wrong room password"**: ask whoever is in the room. Eight wrong passwords of either kind within 10
  minutes lock your address out for the rest of those 10 minutes.
- **"Alex is on Pulp X (built …) and you're on Y (built …)"**: everyone in a session needs the same Pulp
  (the same download); another build may miss or misread some changes. Everyone updates to the newest.
  (Builds from before this check don't say which they are, so it only shows between newer ones.)
- **"The plugin X is missing"**: someone uses a plugin (VST) that isn't installed on your PC (or isn't
  in FL's plugin database: rescan in FL's plugin manager). Click OK. That channel or effect slot keeps
  a placeholder that holds the plugin and its settings, so nothing is lost: it plays for everyone who
  has the plugin and comes back if you install it. It's silent for you. FL warns once per plugin;
  after that, changes to it still arrive (the placeholder keeps the latest settings) and are only
  noted in Pulp's log.
- **Something didn't sync**: tick **Detailed log** in Pulp's **Settings...** (everyone in the session) and carry
  on. When it happens again, note the time, click **Export log...** and attach the zip to an issue,
  one from each person if you can.
- **FL crashed**: attach the crash report zip (see [Backups and crash reports](#backups-and-crash-reports)).
