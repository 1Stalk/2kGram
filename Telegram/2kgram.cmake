# 2kGram UI, Shell & AyuGram Bridge sources (included via a single line in Telegram/CMakeLists.txt)
set(gram2k_files
    2kgram/model/types.h
    2kgram/model/version.h
    2kgram/model/shell_backend.h
    2kgram/packs/pack_manager.h
    2kgram/packs/pack_manager.cpp
    2kgram/packs/smiley_manager.h
    2kgram/packs/smiley_manager.cpp
    2kgram/packs/sound_manager.h
    2kgram/packs/sound_manager.cpp
    2kgram/packs/update_manager.h
    2kgram/packs/update_manager.cpp
    2kgram/ui/qt_compat.h
    2kgram/ui/theme.h
    2kgram/ui/theme.cpp
    2kgram/ui/widgets.h
    2kgram/ui/widgets.cpp
    2kgram/ui/contact_list_window.h
    2kgram/ui/contact_list_window.cpp
    2kgram/ui/chat_window.h
    2kgram/ui/chat_window.cpp
    2kgram/ui/message_renderer.h
    2kgram/ui/message_renderer.cpp
    2kgram/ui/pack_setup_dialog.h
    2kgram/ui/pack_setup_dialog.cpp
    2kgram/ui/proxy_confirm_dialog.h
    2kgram/ui/proxy_confirm_dialog.cpp
    2kgram/ui/update_dialog.h
    2kgram/ui/update_dialog.cpp
    2kgram/ui/smiley_picker_popup.h
    2kgram/ui/smiley_picker_popup.cpp
    2kgram/ui/popup_toast.h
    2kgram/ui/popup_toast.cpp
    2kgram/ui/peer_info_dialog.h
    2kgram/ui/peer_info_dialog.cpp
    2kgram/ui/global_search_dialog.h
    2kgram/ui/global_search_dialog.cpp
    2kgram/ui/login_window.h
    2kgram/ui/login_window.cpp
    2kgram/ui/preferences_dialog.h
    2kgram/ui/preferences_dialog.cpp
    2kgram/ui/message_history_dialog.h
    2kgram/ui/message_history_dialog.cpp
    2kgram/shell/shell.h
    2kgram/shell/shell.cpp
    2kgram/bridge/ayugram_backend.h
    2kgram/bridge/ayugram_backend.cpp
    2kgram/bridge/ayugram_backend_settings.cpp
    2kgram/bridge/host_controller.h
    2kgram/bridge/host_controller.cpp
    2kgram/bridge/login_bridge.h
    2kgram/bridge/login_bridge.cpp
)

nice_target_sources(Telegram ${src_loc}
PRIVATE
    ${gram2k_files}
)

# Disable upstream AyuGram/tdesktop autoupdater (update.ayugram.one); 2kGram uses its own GitHub Releases updater.
target_compile_definitions(Telegram PRIVATE TDESKTOP_DISABLE_AUTOUPDATE)

if (WIN32)
    # Qt 6.11.2 Qt6Network static lib uses DnsQueryEx from dnsapi.lib
    target_link_libraries(Telegram PRIVATE dnsapi)
endif()
