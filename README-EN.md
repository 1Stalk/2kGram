<h1 align="center">NostalgyGram <sup>beta</sup></h1>

<p align="center">
  <!-- TODO: Replace placeholder with final banner .github/banner.png -->
  <img src=".github/banner.png" alt="NostalgyGram Banner" width="820">
</p>

<p align="center">
  [ <a href="README.md">Русский</a> | English ]
</p>

## Features

- Classic **QIP 2010** (**QIP 2005** skin) interface: narrow contact list with statuses, forum topics, and collapsible groups
- Tabbed messaging window or separate chat windows + compact mode
- Animated **Kolobok** smileys and **QIP 2010 / ICQ ("Uh-oh!")** sounds with one-click pack setup
- Powered by **AyuGram** core: Ghost Mode, Anti-Recall (deleted/edited message history), filters, Streamer mode, local Telegram Premium

## Installation

### Windows

Download the latest archive from the [Releases](https://github.com/NostalgyGram/NostalgyGramDesktop/releases) tab, extract it to any folder, and run `NostalgyGram.exe`.

> [!TIP]
> If you experience connection issues, we recommend using [tg-ws-proxy](https://github.com/Flowseal/tg-ws-proxy) by Flowseal.

## Build

Follow the [AyuGramDesktop Windows build guide](https://github.com/AyuGram/AyuGramDesktop/blob/dev/docs/building-win-x64.md) to prepare `ThirdParty` and `Libraries`, then run in **x64 Native Tools Command Prompt**:

```cmd
git submodule update --init --recursive --depth 1
cd Telegram
configure.bat x64 qt6 -D TDESKTOP_API_ID=<API_ID> -D TDESKTOP_API_HASH=<API_HASH>
cmake --build ..\out --config Release --target Telegram -- /m
```

Output binary: `out\Release\NostalgyGram.exe`.

## Credits

- [AyuGramDesktop](https://github.com/AyuGram/AyuGramDesktop) — client base & core features
- [Telegram Desktop](https://github.com/telegramdesktop/tdesktop) — upstream client
- **QIP 2010** — UI and nostalgic UX inspired by **QIP** (created by **Ilkham Zyulkorneev (`INF`)**, QIP 2010 lead developer **Sergey Galezdinov (`Sega-Zero`)**)
- [Kotatogram](https://github.com/kotatogram/kotatogram-desktop), [64Gram](https://github.com/TDesktop-x64/tdesktop), [Forkgram](https://github.com/forkgram/tdesktop)
- Libraries: [SQLite](https://github.com/sqlite/sqlite), [sqlite_orm](https://github.com/fnc12/sqlite_orm), [nlohmann/json](https://github.com/nlohmann/json)

<details>
<summary><sub>Disclaimer</sub></summary>

<sub>NostalgyGramDesktop is an independent, non-commercial open-source project. It is in no way affiliated with, endorsed by, or connected to ICQ, QIP (RBC / Russian Internet Solutions LLC), Telegram, or any other trademark holders. Copyrighted smiley and sound packs are not bundled in the repository or binary releases.</sub>

</details>
