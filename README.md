# NostalgyGramDesktop

Retro QIP 2010 (QIP 2005 skin) desktop interface shell built on top of [AyuGramDesktop](https://github.com/AyuGram/AyuGramDesktop).

## Key Features

- Narrow QIP-style contact list with statuses, forum topics, and collapsible groups
- Separate or tabbed chat windows with Kolobok animated smileys and QIP 2010 / ICQ sounds
- Native AyuGram core under the hood (MTProto, calls, Ghost Mode, Anti-Recall, media viewer)
- Easy upstream sync: isolated `Telegram/SourceFiles/nostalgy/` module + minimal hooks

## Build (Windows x64)

```cmd
git submodule update --init --recursive --depth 1
cd Telegram
configure.bat x64 qt6 -D TDESKTOP_API_ID=<API_ID> -D TDESKTOP_API_HASH=<API_HASH>
cmake --build ..\out --config Release --target Telegram -- /m
```
