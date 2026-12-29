<img src="art/pulp.png" alt="Pulp's icon: an orange with a slice cut out" width="160" align="right">

# Pulp

**Real-time multiplayer for FL Studio 2026.** Everyone runs their own FL Studio, with their own windows and zoom,
and Pulp keeps the song in sync between them over the internet: notes, playlist, mixer, plugins and samples.

Pulp is free and open source. It grew out of [flim](https://github.com/fckwader/flim) by fckwader, and was called flim
until 26.12.

[**Download the latest release**](https://github.com/thatrandomalt/Pulp/releases/latest) · [Guide](GUIDE.md) · [Report a problem](https://github.com/thatrandomalt/Pulp/issues)

> ⚠️ **Unofficial and experimental.** Pulp is not made by, affiliated with or endorsed by Image-Line. It runs extra
> code inside FL Studio's process and can crash it, so save often. It never overwrites your original `.flp` files.

## Requirements

Windows 10 or 11 (64-bit), and FL Studio 2026:

| | Version |
|---|---|
| **Oldest supported** | **26.1.7** (build 26.1.7.5654) |
| Newest tested | 26.2.3 (build 26.2.3.5893) |

Everyone needs the same Pulp version, and an FL Studio at least as new as the host's
([details](GUIDE.md#fl-studio-versions)).

## Quick start

1. Download `pulp-client-win64.zip`, unzip it anywhere and keep its two files together.
2. Run `pulp.exe`. The first time, it asks for your FL Studio folder and a name the others will see.
3. Join or host:
   - **To join**, enter the address and password you got from the host and click **Join**. FL opens and loads the
     session's project.
   - **To host**, pick a password, click **Start hosting** and send the others the address Pulp shows. For people
     outside your network, Pulp can open the port on your router, or you can all use a VPN like Tailscale
     ([how](GUIDE.md#hosting)). Keep Pulp's window open while you host.
4. When you're done, restart FL Studio before working on your own.

Pulp checks for new releases when it starts and asks before it installs one.

## What syncs

- Notes, patterns, playlist clips and tracks, arrangements, markers, tempo and time signatures
- Channels and mixer tracks: levels, names, colors, order and routing
- Plugins, FL's own and VSTs: every knob, presets, and adding, moving or removing them
- Automation clips and what they're linked to
- The sample files your channels, clips and plugins use, sent automatically

Samples loaded inside plugins that compress or encrypt their data, such as Kontakt and Serum 2, don't go along by
themselves. Load those from Pulp's [shared folder](GUIDE.md#the-shared-folder). The guide has the
[full list](GUIDE.md#whats-synced).

**Everyone can edit at once.** While you change something, that knob, plugin, playlist track or channel's notes is
locked to you for a moment, and FL's hint bar tells the others who has it. The host can choose to merge notes
instead. You also see the others' mouse arrows and selections in the piano roll and playlist, and what they just
changed glows in their color.

**Some things stay yours:** play and stop, solo, the main volume, and which pattern and windows you have open. A session
can share some of these, and you can keep single channels or mixer tracks to yourself
([sync options](GUIDE.md#sync-options)).

## If something goes wrong

- **Can't connect:** check the address, that the host is still hosting, and that Windows Firewall lets Pulp in on the
  host's PC.
- **"The plugin X is missing":** someone uses a plugin you don't have. Click OK. It's silent for you, and its settings
  are kept for everyone else.
- **Your song looks out of step:** click **Resync from host...** in Pulp's window.
- **FL crashed or froze:** Pulp saves a report in `Documents\Pulp\Crash reports`. Attach the zip to an
  [issue](https://github.com/thatrandomalt/Pulp/issues).
- **Something didn't sync:** click **Export log...** and attach that zip, from each person if you can.

More messages and what they mean are in the [guide](GUIDE.md#troubleshooting).

## More

- [GUIDE.md](GUIDE.md): everything Pulp does, setting by setting
- [server/README.md](server/README.md): run a dedicated server with rooms, without anyone's FL
- [client/README.md](client/README.md): build Pulp from source, and how the code is laid out

## Credits

- **[thatrandomalt](https://github.com/thatrandomalt)** made Pulp: the FL Studio 2026 port and everything added
  since.
- **[fckwader](https://github.com/fckwader)** created [flim](https://github.com/fckwader/flim), which Pulp is
  built on. fckwader's project isn't responsible for Pulp, so please report its bugs here.
- **[cashflowbeatz](https://github.com/cashflowbeatz)** wrote the note merging (`client/common/flim_notes_crdt.h`,
  used unchanged) and found fixes in upstream flim that Pulp adapted, such as big note edits getting dropped.
  The glow for others' edits is adapted from upstream flim too.
- **[Kanomoly](https://www.youtube.com/@Kanomoly)** drew the orange logo (`art/`), which is Pulp's icon and FL startup splash.

## License

Pulp is licensed under the [Apache License 2.0](LICENSE). In short: you can use it, change it, share it and sell
it, but anything you pass on, whether Pulp or something built from it, must keep the [NOTICE](NOTICE) file and
the license, say what you changed, and credit both Pulp and flim, for example:

> Based on Pulp by thatrandomalt (https://github.com/thatrandomalt/Pulp), which is based on flim by fckwader
> (https://github.com/fckwader/flim).

flim was published without a license, so the code Pulp took from it is still fckwader's, and
`client/common/flim_notes_crdt.h` is still cashflowbeatz's. The Apache License covers what Pulp added and
changed. [NOTICE](NOTICE) says the same.

*FL Studio is a trademark of Image-Line. This project contains no FL Studio code or files. It only talks
to an FL Studio installation that you already have.*
