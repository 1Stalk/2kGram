<h1 align="center">NostalgyGram <sup>beta</sup></h1>

<p align="center">
  <!-- TODO: Заменить заглушку на готовый баннер .github/banner.png -->
  <img src=".github/banner.png" alt="NostalgyGram Banner" width="820">
</p>

<p align="center">
  [ Русский | <a href="README-EN.md">English</a> ]
</p>

## Фишки

- Интерфейс в классическом стиле **QIP 2010** (скин **QIP 2005**): узкий список контактов со статусами, топиками форумов и группами
- Общее окно с вкладками или отдельные окна для чатов + компактный режим
- Живые анимированные смайлы **Kolobok** и звуки **QIP 2010 / ICQ («Uh-oh!»)** с установкой пака в 1 клик
- Возможности ядра **AyuGram**: режим призрака (Ghost Mode), Anti-Recall (история удалений и изменений), фильтры, режим стримера, локальный Telegram Premium

## Установка

### Windows

Скачайте готовый архив со вкладки [Releases](https://github.com/NostalgyGram/NostalgyGramDesktop/releases), распакуйте в любую папку и запустите `NostalgyGram.exe`.

> [!TIP]
> Если возникают проблемы с подключением, рекомендуем использовать [tg-ws-proxy](https://github.com/Flowseal/tg-ws-proxy) от Flowseal.

## Сборка

Предварительную подготовку зависимостей (`ThirdParty` и `Libraries`) выполните по [руководству AyuGramDesktop](https://github.com/AyuGram/AyuGramDesktop/blob/dev/docs/building-win-x64.md). Затем из `x64 Native Tools Command Prompt`:

```cmd
git submodule update --init --recursive --depth 1
cd Telegram
configure.bat x64 qt6 -D TDESKTOP_API_ID=<API_ID> -D TDESKTOP_API_HASH=<API_HASH>
cmake --build ..\out --config Release --target Telegram -- /m
```

Готовый файл: `out\Release\NostalgyGram.exe`.

## Credits

- [AyuGramDesktop](https://github.com/AyuGram/AyuGramDesktop) — основа и ядро клиента
- [Telegram Desktop](https://github.com/telegramdesktop/tdesktop) — оригинальный клиент
- **QIP 2010** — визуальная концепция и ностальгический UX вдохновлены мессенджером **QIP** (создатель **Ильхам Зюлькорнеев (`INF`)**, ведущий разработчик QIP 2010 **Сергей Галездинов (`Sega-Zero`)**)
- [Kotatogram](https://github.com/kotatogram/kotatogram-desktop), [64Gram](https://github.com/TDesktop-x64/tdesktop), [Forkgram](https://github.com/forkgram/tdesktop)
- Библиотеки: [SQLite](https://github.com/sqlite/sqlite), [sqlite_orm](https://github.com/fnc12/sqlite_orm), [nlohmann/json](https://github.com/nlohmann/json)

<details>
<summary><sub>Отказ от ответственности</sub></summary>

<sub>NostalgyGramDesktop — независимый некоммерческий open-source проект. Проект никак не связан с ICQ, QIP (РБК / ООО «Русские Интернет Решения»), Telegram и другими правообладателями; все упомянутые товарные знаки и названия принадлежат их законным владельцам. Защищённые авторским правом смайлы и звуки не включены в репозиторий и релизы проекта.</sub>

</details>
