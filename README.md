<h1 align="center">2kGram<sup>beta</sup></h1>

<p align="center">
  <img src=".github/banner.png" alt="2kGram Banner" width="820">
</p>

<p align="center">
  [ Русский | <a href="README-EN.md">English</a> ]
</p>

**2kGram** задуман как клиент, воссоздающий все возможности Telegram в классическом интерфейсе **QIP**. Сейчас проект находится в **beta**: основное уже работает, но часть функций Telegram ещё в разработке и постепенно переносится в классический интерфейс.

## Фишки

- Интерфейс в классическом стиле **QIP 2010** (скин **QIP 2005**): узкий список контактов со статусами, топиками форумов и группами
- Общее окно с вкладками или отдельные окна для чатов + компактный режим
- Живые анимированные смайлы **Kolobok** и звуки **QIP 2010 / ICQ («Uh-oh!»)** с установкой пака в 1 клик
- Возможности ядра **AyuGram**: режим призрака (Ghost Mode), Anti-Recall (история удалений и изменений), фильтры, режим стримера, локальный Telegram Premium

## Установка

### Windows

Скачайте готовый архив со вкладки [Releases](https://github.com/1Stalk/2kGram/releases), распакуйте в любую папку и запустите `2kGram.exe`.

> [!TIP]
> Если возникают проблемы с подключением, рекомендуем использовать [tg-ws-proxy](https://github.com/Flowseal/tg-ws-proxy) от Flowseal.

## Сборка (Windows x64)

### Требования

- **Visual Studio 2022** (или **Build Tools 2022**) с компонентами:
  - MSVC v143 (`14.44+`, C++ x64/x86)
  - C++ ATL и C++ MFC (v143, x86/x64)
  - Windows 11 SDK (`10.0.26100.0`)
  - CMake (входит в набор *«Разработка классических приложений на C++»*)
- **Git** и **Python 3.10+** (добавленный в `PATH`)

### Инструкция

Откройте **x64 Native Tools Command Prompt for VS 2022** и выполните:

```cmd
mkdir D:\2kGramBuild && cd /d D:\2kGramBuild
git clone https://github.com/1Stalk/2kGram.git
cd 2kGram
git submodule update --init --recursive --depth 1
Telegram\build\prepare\win.bat qt6
```

> `win.bat qt6` автоматически создаст папки `ThirdParty` и `Libraries` рядом с `2kGram` и соберёт зависимости. Первый запуск занимает 1–3 часа, далее кэшируется.

После подготовки зависимостей в том же терминале:

```cmd
cd Telegram
configure.bat x64 qt6 -D TDESKTOP_API_ID=<API_ID> -D TDESKTOP_API_HASH=<API_HASH>
cmake --build ..\out --config Release --target Telegram -- /m
```

`API_ID` и `API_HASH` можно получить на [my.telegram.org](https://my.telegram.org) или взять публичные ключи из [docs/api_credentials.md](docs/api_credentials.md).

Готовый файл: `out\Release\2kGram.exe`.

Хотите помочь проекту? Прочитайте [CONTRIBUTING.md](.github/CONTRIBUTING.md).

## Credits

- [AyuGramDesktop](https://github.com/AyuGram/AyuGramDesktop) — основа и ядро клиента
- [Telegram Desktop](https://github.com/telegramdesktop/tdesktop) — оригинальный клиент
- **QIP 2010** — визуальная концепция и ностальгический UX вдохновлены мессенджером **QIP** (создатель **Ильхам Зюлькорнеев (`INF`)**, ведущий разработчик QIP 2010 **Сергей Галездинов (`Sega-Zero`)**)
- [Kotatogram](https://github.com/kotatogram/kotatogram-desktop), [64Gram](https://github.com/TDesktop-x64/tdesktop), [Forkgram](https://github.com/forkgram/tdesktop)
- Библиотеки: [SQLite](https://github.com/sqlite/sqlite), [sqlite_orm](https://github.com/fnc12/sqlite_orm), [nlohmann/json](https://github.com/nlohmann/json)

<details>
<summary><sub>Отказ от ответственности</sub></summary>

<sub>2kGram — независимый некоммерческий open-source проект. Проект никак не связан с ICQ, QIP (РБК / ООО «Русские Интернет Решения»), Telegram и другими правообладателями; все упомянутые товарные знаки и названия принадлежат их законным владельцам. Защищённые авторским правом смайлы и звуки не включены в репозиторий и релизы проекта.</sub>

</details>
