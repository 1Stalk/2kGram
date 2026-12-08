# NostalgyGram UI, Shell & AyuGram Bridge sources (included via a single line in Telegram/CMakeLists.txt)
set(nostalgy_files
    nostalgy/model/types.h
    nostalgy/model/version.h
    nostalgy/model/shell_backend.h
    nostalgy/packs/pack_manager.h
    nostalgy/packs/pack_manager.cpp
    nostalgy/packs/smiley_manager.h
    nostalgy/packs/smiley_manager.cpp
    nostalgy/packs/sound_manager.h
    nostalgy/packs/sound_manager.cpp
    nostalgy/packs/update_manager.h
    nostalgy/packs/update_manager.cpp
    nostalgy/ui/qt_compat.h
    nostalgy/ui/theme.h
    nostalgy/ui/theme.cpp
    nostalgy/ui/widgets.h
    nostalgy/ui/widgets.cpp
    nostalgy/ui/contact_list_window.h
    nostalgy/ui/contact_list_window.cpp
    nostalgy/ui/chat_window.h
    nostalgy/ui/chat_window.cpp
    nostalgy/ui/message_renderer.h
    nostalgy/ui/message_renderer.cpp
    nostalgy/ui/pack_setup_dialog.h
    nostalgy/ui/pack_setup_dialog.cpp
    nostalgy/ui/proxy_confirm_dialog.h
    nostalgy/ui/proxy_confirm_dialog.cpp
    nostalgy/ui/update_dialog.h
    nostalgy/ui/update_dialog.cpp
    nostalgy/ui/smiley_picker_popup.h
    nostalgy/ui/smiley_picker_popup.cpp
    nostalgy/ui/popup_toast.h
    nostalgy/ui/popup_toast.cpp
    nostalgy/ui/peer_info_dialog.h
    nostalgy/ui/peer_info_dialog.cpp
    nostalgy/ui/global_search_dialog.h
    nostalgy/ui/global_search_dialog.cpp
    nostalgy/ui/login_window.h
    nostalgy/ui/login_window.cpp
    nostalgy/ui/preferences_dialog.h
    nostalgy/ui/preferences_dialog.cpp
    nostalgy/ui/message_history_dialog.h
    nostalgy/ui/message_history_dialog.cpp
    nostalgy/shell/shell.h
    nostalgy/shell/shell.cpp
    nostalgy/bridge/ayugram_backend.h
    nostalgy/bridge/ayugram_backend.cpp
    nostalgy/bridge/ayugram_backend_settings.cpp
    nostalgy/bridge/host_controller.h
    nostalgy/bridge/host_controller.cpp
    nostalgy/bridge/login_bridge.h
    nostalgy/bridge/login_bridge.cpp
)

nice_target_sources(Telegram ${src_loc}
PRIVATE
    ${nostalgy_files}
)

# Disable upstream AyuGram/tdesktop autoupdater (update.ayugram.one); NostalgyGram uses its own GitHub Releases updater.
target_compile_definitions(Telegram PRIVATE TDESKTOP_DISABLE_AUTOUPDATE)

if (WIN32)
    # Qt 6.11.2 Qt6Network static lib uses DnsQueryEx from dnsapi.lib
    target_link_libraries(Telegram PRIVATE dnsapi)
endif()
