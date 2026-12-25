<p align="center"><img src="assets/icon-256.png" width="128" alt="PintaCast logo"></p>

# PintaCast

**Send videos, music, pictures and links from your PC to the TVs on your local network.**
PintaCast works with any UPnP AV / DLNA-compatible TV or receiver, and gains extra functions
when the receiver is [PintaTV](https://github.com/carlosperezco/PintaTV). It is part of
[DonatellaTech](https://donatellatech.com/).

[Español](README.es.md) · [Italiano](README.it.md) · Website: <https://donatellatech.com/Pinta/>

---

## What it does

- Finds the TVs and receivers on the network (SSDP) and recognises PintaTV.
- Sends local files without copying them: PintaCast serves them over HTTP with byte ranges,
  so you can seek, pause and resume.
- Sends links (HTTP, HLS `.m3u8`).
- **Play queue**: drag and drop, add whole folders in natural order (episode 2 before 10),
  open and save `.m3u` lists, reorder, remove, automatic next.
- External subtitles (`.srt`, `.vtt`, `.ass`) found next to the video.
- With PintaTV: audio and subtitle tracks, subtitle size and delay, speed, sleep timer,
  real *end of media* (a Stop from another device does not skip to the next item).
- **Shared queue:** several PintaCast (PC or Android) sending to the same PintaTV see and
  control the same queue.
- **Send to several devices:** tick «Also» on other devices and they play the same as the chosen
  one, following its commands. With PintaTV they stay in sync (tenths of a second) by gently
  adjusting the speed; with other TVs, only differences over 2 s are corrected.
- Interface in English, Spanish and Italian.

<p align="center"><img src="screenshots/pintacast.png" width="720" alt="PintaCast sending a video to PintaTV"></p>

## Download

The Windows installer is on the [Releases](https://github.com/carlosperezco/PintaCast/releases/latest)
page (`PintaCast-X.Y.Z-win64.exe`). It installs in *Program Files\DonatellaTech\PintaCast*
and can add a Windows Firewall rule limited to **private networks**, which is needed for
the TV to download the files from the PC.

Each release also includes `licenses/` (all third-party licenses) and, when needed, the
source code of the bundled third-party libraries.

## Build

PintaCast uses the shared core from the PintaTV repository, included as a **git submodule**
in `external/PintaTV`.

### Windows (MSYS2, *UCRT64* terminal)

```bash
pacman -S --needed git mingw-w64-ucrt-x86_64-toolchain mingw-w64-ucrt-x86_64-cmake \
    mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-pkgconf mingw-w64-ucrt-x86_64-gtk3
git clone --recurse-submodules https://github.com/carlosperezco/PintaCast.git
cd PintaCast
cmake -S . -B build -G Ninja && cmake --build build
./build/pintacast.exe
```

If you cloned without `--recurse-submodules`, run `git submodule update --init`.

Installer: `./empaquetar_windows.sh --fuentes --instalador` (needs
`pacman -S zip mingw-w64-ucrt-x86_64-nsis`). The result is in `instalador/`.

### Linux (Debian/Ubuntu)

```bash
sudo apt install build-essential cmake ninja-build pkg-config libgtk-3-dev git
git clone --recurse-submodules https://github.com/carlosperezco/PintaCast.git
cd PintaCast
cmake -S . -B build -G Ninja && cmake --build build
./build/pintacast
```

### Command line

```
pintacast --list                               list TVs and receivers
pintacast --device "Living room" --send <file|folder|list.m3u|URL>...
pintacast --control --next | --previous | --play-index N | --pause | --play
pintacast --help                               all options
```

## Privacy: the minimum indispensable

No accounts, no cloud, no telemetry and no ads. PintaCast only talks to devices on your
local network.

- It **does not store the queue, history or anything about what you send**. A list is saved
  only when you choose *Save list*, to the file you choose.
- A file is reachable only while it is in the queue, through an address with a random code.
- Its only file is `settings.conf` (`%APPDATA%\DonatellaTech\PintaCast\` or
  `~/.config/donatellatech/pintacast/`). It holds the language, the last TV used, the last
  folder opened and the port.

## Architecture

```
external/PintaTV/core   vtvcore + vtvsender (submodule): network, protocols, queue, file server
app/                    entry point, settings, command line
gui/                    GTK 3 window (no business logic)
packaging/              NSIS installer and winget templates
empaquetar_windows.sh   dist/ with DLLs, GTK resources and licenses; installer
```

Full description (Spanish): [ARQUITECTURA.md](ARQUITECTURA.md). The internal prefix `vtv`
(`vtvcore`, `vtv::`) comes from the project's working name, *VirtualTV*; it is kept to avoid
renaming every file.

*DLNA® is a trademark of the Digital Living Network Alliance. PintaCast is not DLNA-certified;
it is compatible with UPnP AV / DLNA devices.*

## The name

*Pinta* honours *Chelonoidis abingdonii*, the Pinta Island giant tortoise of the Galápagos.
PintaCast's logo is PintaTV's tortoise with a red screen.

## License

[MIT](LICENSE) — Copyright (c) 2026 Carlos N. Perez-Montenegro (DonatellaTech).
Third-party libraries: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Support the project

If PintaCast is useful to you, you can [buy me a coffee](https://buymeacoffee.com/carlosnperezm).
It is a voluntary donation: it does not entitle you to support, priority or new features,
and it is not a payment or a subscription to a service.

Bugs and suggestions: [issues](https://github.com/carlosperezco/PintaCast/issues) ·
contact: contacto@donatellatech.com
