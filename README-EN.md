<h1 align="center">2kGram<sup>beta</sup></h1>

<p align="center">
  <img src=".github/banner.png" alt="2kGram Banner" width="820">
</p>

<p align="center">
  [ <a href="README.md">Русский</a> | English ]
</p>

**2kGram** is a desktop client aimed at recreating the full functionality of Telegram inside the classic **QIP** interface. The project is currently in **beta**: core features are already usable, while the remaining Telegram capabilities are still in progress and being gradually adapted to the classic UI.

## Features

- Classic **QIP 2010** (**QIP 2005** skin) interface: narrow contact list with statuses, forum topics, and collapsible groups
- Tabbed messaging window or separate chat windows + compact mode
- Animated **Kolobok** smileys and **QIP 2010 / ICQ ("Uh-oh!")** sounds with one-click pack setup
- Powered by **AyuGram** core: Ghost Mode, Anti-Recall (deleted/edited message history), filters, Streamer mode, local Telegram Premium

## Installation

### Windows

Download the latest archive from the [Releases](https://github.com/1Stalk/2kGram/releases) tab, extract it to any folder, and run `2kGram.exe`.

> [!TIP]
> If you experience connection issues, we recommend using [tg-ws-proxy](https://github.com/Flowseal/tg-ws-proxy) by Flowseal.

## Build (Windows x64)

### Requirements

- **Visual Studio 2022** (or **Build Tools 2022**) with:
  - MSVC v143 (`14.44+`, C++ x64/x86)
  - C++ ATL & C++ MFC (v143, x86/x64)
  - Windows 11 SDK (`10.0.26100.0`)
  - CMake (included in *Desktop development with C++*)
- **Git** and **Python 3.10+** (added to `PATH`)

### Steps

Open **x64 Native Tools Command Prompt for VS 2022** and run:

```cmd
mkdir D:\2kGramBuild && cd /d D:\2kGramBuild
git clone https://github.com/1Stalk/2kGram.git
cd 2kGram
git submodule update --init --recursive --depth 1
Telegram\build\prepare\win.bat qt6
```

> `win.bat qt6` automatically creates `ThirdParty` and `Libraries` next to `2kGram` and builds dependencies. The first run takes 1–3 hours and is cached afterward.

Once dependencies are ready, run in the same terminal:

```cmd
cd Telegram
configure.bat x64 qt6 -D TDESKTOP_API_ID=<API_ID> -D TDESKTOP_API_HASH=<API_HASH>
cmake --build ..\out --config Release --target Telegram -- /m
```

You can get `API_ID` and `API_HASH` at [my.telegram.org](https://my.telegram.org) or use the public keys from [docs/api_credentials.md](docs/api_credentials.md).

Output binary: `out\Release\2kGram.exe`.

Want to contribute? See [CONTRIBUTING.md](.github/CONTRIBUTING.md).

## Credits

- [AyuGramDesktop](https://github.com/AyuGram/AyuGramDesktop) — client base & core features
- [Telegram Desktop](https://github.com/telegramdesktop/tdesktop) — upstream client
- **QIP 2010** — UI and nostalgic UX inspired by **QIP** (created by **Ilkham Zyulkorneev (`INF`)**, QIP 2010 lead developer **Sergey Galezdinov (`Sega-Zero`)**)
- [Kotatogram](https://github.com/kotatogram/kotatogram-desktop), [64Gram](https://github.com/TDesktop-x64/tdesktop), [Forkgram](https://github.com/forkgram/tdesktop)
- Libraries: [SQLite](https://github.com/sqlite/sqlite), [sqlite_orm](https://github.com/fnc12/sqlite_orm), [nlohmann/json](https://github.com/nlohmann/json)

<details>
<summary><sub>Disclaimer</sub></summary>

<sub>2kGram is an independent, non-commercial open-source project. It is in no way affiliated with, endorsed by, or connected to ICQ, QIP (RBC / Russian Internet Solutions LLC), Telegram, or any other trademark holders. Copyrighted smiley and sound packs are not bundled in the repository or binary releases.</sub>

</details>
