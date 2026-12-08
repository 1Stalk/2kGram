#pragma once

#include "2kgram/model/types.h"

#include <QtCore/QHash>
#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QString>
#include <QtCore/QTimer>
#include <memory>

namespace Gram2k {

class IShellBackend;
class ContactListWindow;
class ChatWindow;
class MessageHistoryDialog;
class PackManager;
class PackSetupDialog;
class PopupToast;
class SmileyManager;
class SoundManager;
class UpdateDialog;
class UpdateManager;

class Shell : public QObject {
	Q_OBJECT

public:
	explicit Shell(IShellBackend *backend, const QString &settingsPath = QString(), QObject *parent = nullptr);
	~Shell() override;

	void showContactList();
	void hideAllWindows();
	void activateAllWindows();
	[[nodiscard]] bool hasActiveWindow() const;

	[[nodiscard]] ChatWindowMode chatMode() const { return _chatMode; }
	void setChatMode(ChatWindowMode mode);
	void toggleChatMode();

	[[nodiscard]] bool compactMode() const { return _compactMode; }
	void setCompactMode(bool compact);

	[[nodiscard]] bool sendOnEnter() const { return _settings.sendOnEnter; }
	void setSendOnEnter(bool sendOnEnter);

	[[nodiscard]] PackManager *packManager() const { return _packManager.get(); }
	[[nodiscard]] SmileyManager *smileyManager() const { return _smileyManager.get(); }
	[[nodiscard]] SoundManager *soundManager() const { return _soundManager.get(); }
	[[nodiscard]] UpdateManager *updateManager() const { return _updateManager.get(); }

	ContactListWindow *contactListWindow() const;
	PopupToast *popupToast() const;
	ChatWindow *openChat(const ChatKey &chat);
	ChatWindow *openChat(PeerKey peerId) { return openChat(ChatKey{ peerId, 0 }); }
	ChatWindow *openChatAtMessage(const ChatKey &chat, MessageKey msgId);
	void showPeerInfo(PeerKey peerId);
	void showGlobalSearch();
	void showPreferences(int sectionIndex = -1, int subTabIndex = -1, QWidget *parentOverride = nullptr);
	void showHistory(PeerKey peerId = 0, bool focusSearch = false);
	void showPackSetup();
	void maybePromptFirstRunPackSetup();
	void showUpdates(bool triggerCheck = true);
	void maybeAutoCheckUpdates();
	bool handleProxyLink(const QString &urlStr, QWidget *parentOverride = nullptr);
	void promptApplyProxy(const ProxyServerItem &item, QWidget *parentOverride = nullptr);
	void showLoginWindow();
	void showPopup(const ChatKey &chat, const QString &senderName, const QString &text, bool autoHide = true);

Q_SIGNALS:
	void quitRequested();

private:
	void loadSettings();
	void saveSettings() const;
	void scheduleSaveSettings();
	void reloadInstalledPacks();
	void syncSoundPolicy();
	void syncSmileyOptionsToChats();
	void wireChatWindow(ChatWindow *win);
	[[nodiscard]] bool isChatActiveOnScreen(const ChatKey &chat) const;

	IShellBackend *_backend = nullptr;
	QString _settingsPath;
	ChatWindowMode _chatMode = ChatWindowMode::Tabbed;
	bool _compactMode = false;
	SettingsSnapshot _settings;
	QTimer _saveSettingsTimer;

	std::unique_ptr<PackManager> _packManager;
	std::unique_ptr<SmileyManager> _smileyManager;
	std::unique_ptr<SoundManager> _soundManager;
	std::unique_ptr<UpdateManager> _updateManager;
	QPointer<PackSetupDialog> _packSetupDialog;
	QPointer<UpdateDialog> _updateDialog;
	QPointer<MessageHistoryDialog> _historyDialog;

	std::unique_ptr<ContactListWindow> _contactList;
	std::unique_ptr<PopupToast> _popup;
	QPointer<ChatWindow> _tabbedWindow;
	QHash<ChatKey, QPointer<ChatWindow>> _separateWindows;
};

} // namespace Gram2k
