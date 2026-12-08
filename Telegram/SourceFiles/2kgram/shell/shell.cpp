#include "2kgram/shell/shell.h"

#include "2kgram/model/shell_backend.h"
#include "2kgram/packs/pack_manager.h"
#include "2kgram/packs/smiley_manager.h"
#include "2kgram/packs/sound_manager.h"
#include "2kgram/packs/update_manager.h"
#include "2kgram/ui/chat_window.h"
#include "2kgram/ui/contact_list_window.h"
#include "2kgram/ui/global_search_dialog.h"
#include "2kgram/ui/login_window.h"
#include "2kgram/ui/message_history_dialog.h"
#include "2kgram/ui/pack_setup_dialog.h"
#include "2kgram/ui/peer_info_dialog.h"
#include "2kgram/ui/popup_toast.h"
#include "2kgram/ui/preferences_dialog.h"
#include "2kgram/ui/proxy_confirm_dialog.h"
#include "2kgram/ui/theme.h"
#include "2kgram/ui/update_dialog.h"

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>

namespace Gram2k {

namespace {

constexpr PeerKey kUpdateToastPeerId = ~PeerKey(0);

} // namespace

Shell::Shell(IShellBackend *backend, const QString &settingsPath, QObject *parent)
: QObject(parent)
, _backend(backend)
, _settingsPath(settingsPath)
, _smileyManager(std::make_unique<SmileyManager>(this))
, _soundManager(std::make_unique<SoundManager>(this))
, _contactList(std::make_unique<ContactListWindow>(backend))
, _popup(std::make_unique<PopupToast>()) {
	if (_settingsPath.isEmpty()) {
		const QString cfgDir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
		if (!cfgDir.isEmpty()) {
			_settingsPath = QDir(cfgDir).filePath(QStringLiteral("2kgram.ini"));
		}
	}

	const QString packsDir = _settingsPath.isEmpty()
		? QString()
		: QDir(QFileInfo(_settingsPath).absolutePath()).filePath(QStringLiteral("2kgram_packs/active"));
	_packManager = std::make_unique<PackManager>(packsDir, this);
	connect(_packManager.get(), &PackManager::packsChanged, this, &Shell::reloadInstalledPacks);

	const QString updatesDir = _settingsPath.isEmpty()
		? QString()
		: QDir(QFileInfo(_settingsPath).absolutePath()).filePath(QStringLiteral("2kgram_updates"));
	_updateManager = std::make_unique<UpdateManager>(updatesDir, this);

	_saveSettingsTimer.setSingleShot(true);
	_saveSettingsTimer.setInterval(250);
	connect(&_saveSettingsTimer, &QTimer::timeout, this, [this] { saveSettings(); });

	loadSettings();
	if (!_settings.updateFeedUrl.isEmpty()) {
		_updateManager->setFeedUrl(_settings.updateFeedUrl);
	}
	connect(_updateManager.get(), &UpdateManager::updateAvailable, this, [this](const UpdateReleaseInfo &info, bool manualCheck) {
		if (!manualCheck && info.version != _settings.skippedUpdateVersion) {
			showPopup(
				ChatKey{ kUpdateToastPeerId, 0 },
				QStringLiteral("Обновление 2kGram"),
				QStringLiteral("Доступна версия v%1! Нажмите, чтобы скачать и установить.").arg(info.version),
				false);
		}
	});
	connect(_updateManager.get(), &UpdateManager::restartRequested, this, [this] {
		saveSettings();
		Q_EMIT quitRequested();
	});
	reloadInstalledPacks();
	syncSoundPolicy();

	if (_contactList) {
		_contactList->setShowOffline(_settings.showOfflineContacts);
		if (_settings.contactListSize.isValid()) {
			_contactList->resize(_settings.contactListSize);
		}
		connect(_contactList.get(), &ContactListWindow::windowResized, this, [this](const QSize &sz) {
			if (sz.width() >= 220 && sz.height() >= 300) {
				_settings.contactListSize = sz;
				scheduleSaveSettings();
			}
		});
	}

	connect(_contactList.get(), &ContactListWindow::openChatRequested, this, [this](const ChatKey &chat) {
		openChat(chat);
	});
	connect(_contactList.get(), &ContactListWindow::userDetailsRequested, this, &Shell::showPeerInfo);
	connect(_contactList.get(), &ContactListWindow::historyRequested, this, [this](PeerKey peerId) { showHistory(peerId, false); });
	connect(_contactList.get(), &ContactListWindow::globalSearchRequested, this, &Shell::showGlobalSearch);
	connect(_contactList.get(), &ContactListWindow::preferencesRequested, this, [this] { showPreferences(); });
	connect(_contactList.get(), &ContactListWindow::packSetupRequested, this, &Shell::showPackSetup);
	connect(_contactList.get(), &ContactListWindow::checkUpdatesRequested, this, [this] { showUpdates(true); });
	connect(_contactList.get(), &ContactListWindow::loginPreviewRequested, this, &Shell::showLoginWindow);
	connect(_contactList.get(), &ContactListWindow::toggleChatModeRequested, this, &Shell::toggleChatMode);
	connect(_contactList.get(), &ContactListWindow::showDemoPopupRequested, this, [this] {
		showPopup(ChatKey{ 1002, 0 }, QStringLiteral("Elena"), QStringLiteral("[Echo] Привет! Проверка всплывающего уведомления QIP 2005!"));
	});
	connect(_contactList.get(), &ContactListWindow::quitRequested, this, &Shell::quitRequested);

	connect(_popup.get(), &PopupToast::clicked, this, [this](const ChatKey &chat) {
		if (chat.peerId == kUpdateToastPeerId) {
			showUpdates(false);
		} else {
			openChat(chat);
		}
	});

	if (_backend) {
		_backend->setSoundNotificationsEnabled(_settings.playSounds);
		connect(_backend, &IShellBackend::incomingPopupRequested, this, [this](const ChatKey &chat, const QString &sender, const QString &text) {
			const bool activeForChat = isChatActiveOnScreen(chat);
			if (activeForChat) {
				_backend->markChatRead(chat);
			}
			if (_settings.showPopups) {
				showPopup(chat, sender, text, true);
			}
			const bool muteActive = activeForChat && _settings.soundMuteInActiveChat;
			if (_soundManager && !muteActive && (!_backend->ghostModeActive())) {
				_soundManager->play(SoundEvent::IncomingMessage);
			}
		});
		connect(_backend, &IShellBackend::outgoingMessageSent, this, [this](PeerKey) {
			if (_soundManager) {
				_soundManager->play(SoundEvent::OutgoingMessage);
			}
		});
		connect(_backend, &IShellBackend::contactCameOnline, this, [this](PeerKey) {
			if (_soundManager) {
				_soundManager->play(SoundEvent::ContactOnline);
			}
		});
		connect(_backend, &IShellBackend::soundNotificationsChanged, this, [this](bool enabled) {
			if (_settings.playSounds != enabled) {
				_settings.playSounds = enabled;
				syncSoundPolicy();
				scheduleSaveSettings();
			}
		});
		connect(_backend, &IShellBackend::sessionConnected, this, [this] {
			if (_soundManager) {
				_soundManager->play(SoundEvent::Startup);
			}
			maybePromptFirstRunPackSetup();
			QTimer::singleShot(4000, this, &Shell::maybeAutoCheckUpdates);
		});
		connect(_backend, &IShellBackend::proxyLinkRequested, this, [this](const QString &urlStr) {
			handleProxyLink(urlStr);
		});
	}
}

Shell::~Shell() {
	if (_saveSettingsTimer.isActive()) {
		_saveSettingsTimer.stop();
	}
	saveSettings();
	if (_tabbedWindow) {
		_tabbedWindow->deleteLater();
	}
	for (auto it = _separateWindows.begin(); it != _separateWindows.end(); ++it) {
		if (it.value()) {
			it.value()->deleteLater();
		}
	}
	_separateWindows.clear();
}

void Shell::showContactList() {
	if (!_contactList) return;
	_contactList->show();
	_contactList->raise();
	_contactList->activateWindow();
}

void Shell::hideAllWindows() {
	if (_contactList) _contactList->hide();
	if (_tabbedWindow) _tabbedWindow->hide();
	for (auto it = _separateWindows.begin(); it != _separateWindows.end(); ++it) {
		if (it.value()) it.value()->hide();
	}
}

void Shell::activateAllWindows() {
	showContactList();
	if (_tabbedWindow) {
		_tabbedWindow->show();
		_tabbedWindow->raise();
	}
	for (auto it = _separateWindows.begin(); it != _separateWindows.end(); ++it) {
		if (it.value()) {
			it.value()->show();
			it.value()->raise();
		}
	}
}

bool Shell::hasActiveWindow() const {
	if (_contactList && _contactList->isActiveWindow()) {
		return true;
	}
	if (_tabbedWindow && _tabbedWindow->isActiveWindow()) {
		return true;
	}
	for (auto it = _separateWindows.begin(); it != _separateWindows.end(); ++it) {
		if (it.value() && it.value()->isActiveWindow()) {
			return true;
		}
	}
	return false;
}

bool Shell::isChatActiveOnScreen(const ChatKey &chat) const {
	if (!chat.isValid()) return false;
	auto matchesChat = [&chat](const ChatKey &active) {
		if (!active.isValid()) return false;
		if (active == chat) return true;
		return active.peerId == chat.peerId && (!active.isTopic() || !chat.isTopic());
	};
	if (_tabbedWindow
		&& _tabbedWindow->isVisible()
		&& !_tabbedWindow->isMinimized()
		&& _tabbedWindow->isActiveWindow()
		&& matchesChat(_tabbedWindow->activeChatKey())) {
		return true;
	}
	for (auto it = _separateWindows.cbegin(); it != _separateWindows.cend(); ++it) {
		ChatWindow *win = it.value();
		if (win && win->isVisible() && !win->isMinimized() && win->isActiveWindow()
			&& matchesChat(win->activeChatKey())) {
			return true;
		}
	}
	return false;
}

void Shell::setChatMode(ChatWindowMode mode) {
	if (_chatMode == mode) return;

	QVector<ChatKey> openChats;
	ChatKey activeChat;
	if (_chatMode == ChatWindowMode::Tabbed && _tabbedWindow) {
		openChats = _tabbedWindow->openChatKeys();
		activeChat = _tabbedWindow->activeChatKey();
		_tabbedWindow->close();
		_tabbedWindow->deleteLater();
		_tabbedWindow = nullptr;
	} else {
		for (auto it = _separateWindows.begin(); it != _separateWindows.end(); ++it) {
			if (it.value()) {
				openChats.append(it.key());
				if (it.value()->isActiveWindow() || !activeChat.isValid()) {
					activeChat = it.key();
				}
				it.value()->close();
				it.value()->deleteLater();
			}
		}
		_separateWindows.clear();
	}

	_chatMode = mode;
	_settings.defaultChatMode = mode;
	saveSettings();
	for (const ChatKey &k : openChats) {
		openChat(k);
	}
	if (activeChat.isValid()) {
		openChat(activeChat);
	}
}

void Shell::toggleChatMode() {
	setChatMode(_chatMode == ChatWindowMode::Separate ? ChatWindowMode::Tabbed : ChatWindowMode::Separate);
}

void Shell::setCompactMode(bool compact) {
	_compactMode = compact;
	_settings.compactMode = compact;
	saveSettings();
	if (_tabbedWindow) {
		_tabbedWindow->setCompactMode(compact);
	}
	for (auto it = _separateWindows.begin(); it != _separateWindows.end(); ++it) {
		if (it.value()) {
			it.value()->setCompactMode(compact);
		}
	}
}

void Shell::setSendOnEnter(bool sendOnEnter) {
	_settings.sendOnEnter = sendOnEnter;
	saveSettings();
	if (_tabbedWindow) {
		_tabbedWindow->setSendOnEnter(sendOnEnter);
	}
	for (auto it = _separateWindows.begin(); it != _separateWindows.end(); ++it) {
		if (it.value()) {
			it.value()->setSendOnEnter(sendOnEnter);
		}
	}
}

void Shell::loadSettings() {
	if (_settingsPath.isEmpty()) return;
	QSettings ini(_settingsPath, QSettings::IniFormat);

	const QString modeStr = ini.value(QStringLiteral("window/chatMode"), QStringLiteral("tabbed")).toString();
	_chatMode = (modeStr == QStringLiteral("separate"))
		? ChatWindowMode::Separate
		: ChatWindowMode::Tabbed;
	_settings.defaultChatMode = _chatMode;

	_compactMode = ini.value(QStringLiteral("window/compactMode"), false).toBool();
	_settings.compactMode = _compactMode;

	_settings.sendOnEnter = ini.value(QStringLiteral("messaging/sendOnEnter"), true).toBool();
	_settings.convertSmiliesToEmojiOnSend = ini.value(QStringLiteral("messaging/convertSmiliesToEmoji"), true).toBool();
	_settings.renderEmojiAsKoloboks = ini.value(QStringLiteral("messaging/renderEmojiAsKoloboks"), true).toBool();
	_settings.showOfflineContacts = ini.value(QStringLiteral("contacts/showOffline"), true).toBool();

	_settings.showPopups = ini.value(QStringLiteral("events/showPopups"), true).toBool();
	_settings.popupDurationSec = qBound(1, ini.value(QStringLiteral("events/popupDurationSec"), 5).toInt(), 30);
	_settings.playSounds = ini.value(QStringLiteral("sounds/enabled"), true).toBool();
	_settings.soundIncoming = ini.value(QStringLiteral("sounds/incoming"), true).toBool();
	_settings.soundUseUhOh = ini.value(QStringLiteral("sounds/useUhOhIncoming"), true).toBool();
	_settings.soundMuteInActiveChat = ini.value(QStringLiteral("sounds/muteInActiveChat"), true).toBool();
	_settings.soundOutgoing = ini.value(QStringLiteral("sounds/outgoing"), true).toBool();
	_settings.soundOnline = ini.value(QStringLiteral("sounds/online"), false).toBool();
	_settings.soundStartup = ini.value(QStringLiteral("sounds/startup"), true).toBool();
	_settings.packSetupPrompted = ini.value(QStringLiteral("packs/setupPrompted"), false).toBool();
	_settings.autoCheckUpdates = ini.value(QStringLiteral("updates/autoCheck"), true).toBool();
	_settings.lastUpdateCheckEpoch = ini.value(QStringLiteral("updates/lastCheckEpoch"), 0).toLongLong();
	_settings.skippedUpdateVersion = ini.value(QStringLiteral("updates/skippedVersion")).toString();
	_settings.updateFeedUrl = ini.value(QStringLiteral("updates/feedUrl")).toString();

	const int clW = qBound(220, ini.value(QStringLiteral("window/contactListWidth"), 274).toInt(), 1200);
	const int clH = qBound(320, ini.value(QStringLiteral("window/contactListHeight"), 560).toInt(), 1600);
	_settings.contactListSize = QSize(clW, clH);

	const int chatW = qBound(360, ini.value(QStringLiteral("window/chatWidth"), 560).toInt(), 2000);
	const int chatH = qBound(260, ini.value(QStringLiteral("window/chatHeight"), 440).toInt(), 1600);
	_settings.chatWindowSize = QSize(chatW, chatH);
}

void Shell::saveSettings() const {
	if (_settingsPath.isEmpty()) return;
	QDir().mkpath(QFileInfo(_settingsPath).absolutePath());
	QSettings ini(_settingsPath, QSettings::IniFormat);
	ini.setValue(QStringLiteral("window/chatMode"),
		_chatMode == ChatWindowMode::Separate ? QStringLiteral("separate") : QStringLiteral("tabbed"));
	ini.setValue(QStringLiteral("window/compactMode"), _compactMode);
	ini.setValue(QStringLiteral("window/contactListWidth"), _settings.contactListSize.width());
	ini.setValue(QStringLiteral("window/contactListHeight"), _settings.contactListSize.height());
	ini.setValue(QStringLiteral("window/chatWidth"), _settings.chatWindowSize.width());
	ini.setValue(QStringLiteral("window/chatHeight"), _settings.chatWindowSize.height());
	ini.setValue(QStringLiteral("messaging/sendOnEnter"), _settings.sendOnEnter);
	ini.setValue(QStringLiteral("messaging/convertSmiliesToEmoji"), _settings.convertSmiliesToEmojiOnSend);
	ini.setValue(QStringLiteral("messaging/renderEmojiAsKoloboks"), _settings.renderEmojiAsKoloboks);
	ini.setValue(QStringLiteral("contacts/showOffline"), _settings.showOfflineContacts);
	ini.setValue(QStringLiteral("events/showPopups"), _settings.showPopups);
	ini.setValue(QStringLiteral("events/popupDurationSec"), _settings.popupDurationSec);
	ini.setValue(QStringLiteral("sounds/enabled"), _settings.playSounds);
	ini.setValue(QStringLiteral("sounds/incoming"), _settings.soundIncoming);
	ini.setValue(QStringLiteral("sounds/useUhOhIncoming"), _settings.soundUseUhOh);
	ini.setValue(QStringLiteral("sounds/muteInActiveChat"), _settings.soundMuteInActiveChat);
	ini.setValue(QStringLiteral("sounds/outgoing"), _settings.soundOutgoing);
	ini.setValue(QStringLiteral("sounds/online"), _settings.soundOnline);
	ini.setValue(QStringLiteral("sounds/startup"), _settings.soundStartup);
	ini.setValue(QStringLiteral("packs/setupPrompted"), _settings.packSetupPrompted);
	ini.setValue(QStringLiteral("updates/autoCheck"), _settings.autoCheckUpdates);
	ini.setValue(QStringLiteral("updates/lastCheckEpoch"), _settings.lastUpdateCheckEpoch);
	ini.setValue(QStringLiteral("updates/skippedVersion"), _settings.skippedUpdateVersion);
	if (!_settings.updateFeedUrl.isEmpty()) {
		ini.setValue(QStringLiteral("updates/feedUrl"), _settings.updateFeedUrl);
	}
	ini.sync();
}

void Shell::reloadInstalledPacks() {
	if (!_packManager) return;
	if (_smileyManager) {
		_smileyManager->loadFromDirectory(_packManager->smiliesDir());
	}
	if (_soundManager) {
		_soundManager->loadFromDirectory(_packManager->soundsDir());
	}
	const QString customSkin = _settings.skinPath.trimmed();
	if (!customSkin.isEmpty() && QDir(customSkin).exists()) {
		Theme::setSkinAssetsDir(customSkin);
	} else if (_packManager->status().skinInstalled) {
		Theme::setSkinAssetsDir(_packManager->skinDir());
	}
	if (_contactList) {
		_contactList->refreshThemeIcons();
	}
	const QIcon winIcon = Theme::appWindowIcon();
	if (_tabbedWindow) {
		_tabbedWindow->setWindowIcon(winIcon);
	}
	for (auto it = _separateWindows.begin(); it != _separateWindows.end(); ++it) {
		if (it.value()) {
			it.value()->setWindowIcon(winIcon);
		}
	}
	if (_historyDialog) {
		_historyDialog->setWindowIcon(winIcon);
	}
	if (_updateDialog) {
		_updateDialog->setWindowIcon(winIcon);
	}
}

void Shell::syncSoundPolicy() {
	if (_soundManager) {
		SoundPolicy pol;
		pol.masterEnabled = _settings.playSounds;
		pol.incomingEnabled = _settings.soundIncoming;
		pol.useUhOhIncoming = _settings.soundUseUhOh;
		pol.outgoingEnabled = _settings.soundOutgoing;
		pol.onlineEnabled = _settings.soundOnline;
		pol.startupEnabled = _settings.soundStartup;
		_soundManager->setPolicy(pol);
	}
	if (_backend && _backend->soundNotificationsEnabled() != _settings.playSounds) {
		_backend->setSoundNotificationsEnabled(_settings.playSounds);
	}
}

void Shell::syncSmileyOptionsToChats() {
	if (_tabbedWindow) {
		_tabbedWindow->setSmileyOptions(_settings.convertSmiliesToEmojiOnSend, _settings.renderEmojiAsKoloboks);
	}
	for (auto it = _separateWindows.begin(); it != _separateWindows.end(); ++it) {
		if (it.value()) {
			it.value()->setSmileyOptions(_settings.convertSmiliesToEmojiOnSend, _settings.renderEmojiAsKoloboks);
		}
	}
}

void Shell::scheduleSaveSettings() {
	if (!_settingsPath.isEmpty()) {
		_saveSettingsTimer.start();
	}
}

ContactListWindow *Shell::contactListWindow() const {
	return _contactList.get();
}

PopupToast *Shell::popupToast() const {
	return _popup.get();
}

void Shell::wireChatWindow(ChatWindow *win) {
	connect(win, &ChatWindow::toggleWindowModeRequested, this, &Shell::toggleChatMode);
	connect(win, &ChatWindow::compactModeChanged, this, [this](bool compact) {
		if (_compactMode != compact) {
			setCompactMode(compact);
		}
	});
	connect(win, &ChatWindow::userDetailsRequested, this, &Shell::showPeerInfo);
	connect(win, &ChatWindow::historyRequested, this, [this](PeerKey peerId) { showHistory(peerId, false); });
	connect(win, &ChatWindow::historySearchRequested, this, [this](PeerKey peerId) { showHistory(peerId, true); });
	connect(win, &ChatWindow::preferencesRequested, this, [this] { showPreferences(0); });
	connect(win, &ChatWindow::setupPackRequested, this, &Shell::showPackSetup);
	connect(win, &ChatWindow::openChatRequested, this, [this](const ChatKey &chat) {
		openChat(chat);
	});
	connect(win, &ChatWindow::windowResized, this, [this](const QSize &sz) {
		if (sz.width() >= 360 && sz.height() >= 260) {
			_settings.chatWindowSize = sz;
			scheduleSaveSettings();
		}
	});
}

ChatWindow *Shell::openChat(const ChatKey &chat) {
	if (!chat.isValid()) return nullptr;

	// If user opens a Forum peer directly with topicRootId == 0, try picking its first/General topic if known.
	ChatKey resolved = chat;
	if (_backend && !resolved.isTopic()) {
		const auto info = _backend->contact(resolved.peerId);
		if (info.isForum) {
			const auto tList = _backend->topics(resolved.peerId);
			if (!tList.isEmpty()) {
				resolved.topicRootId = tList.first().topicRootId;
			} else {
				_backend->requestTopics(resolved.peerId);
				resolved.topicRootId = 1; // Telegram General topic ID
			}
		}
	}

	if (_chatMode == ChatWindowMode::Tabbed) {
		if (!_tabbedWindow) {
			_tabbedWindow = new ChatWindow(_backend, ChatWindowMode::Tabbed);
			_tabbedWindow->setAttribute(Qt::WA_DeleteOnClose, true);
			if (_settings.chatWindowSize.isValid()) {
				_tabbedWindow->resize(_settings.chatWindowSize);
			}
			_tabbedWindow->setCompactMode(_compactMode);
			_tabbedWindow->setSendOnEnter(_settings.sendOnEnter);
			_tabbedWindow->setSmileyOptions(_settings.convertSmiliesToEmojiOnSend, _settings.renderEmojiAsKoloboks);
			_tabbedWindow->setSmileyManager(_smileyManager.get());
			wireChatWindow(_tabbedWindow);
		}
		_tabbedWindow->addOrSelectChat(resolved);
		_tabbedWindow->show();
		_tabbedWindow->raise();
		_tabbedWindow->activateWindow();
		return _tabbedWindow;
	}

	if (auto existing = _separateWindows.value(resolved); existing) {
		existing->show();
		existing->raise();
		existing->activateWindow();
		return existing;
	}

	auto *win = new ChatWindow(_backend, ChatWindowMode::Separate);
	win->setAttribute(Qt::WA_DeleteOnClose, true);
	if (_settings.chatWindowSize.isValid()) {
		win->resize(_settings.chatWindowSize);
	}
	win->setCompactMode(_compactMode);
	win->setSendOnEnter(_settings.sendOnEnter);
	win->setSmileyOptions(_settings.convertSmiliesToEmojiOnSend, _settings.renderEmojiAsKoloboks);
	win->setSmileyManager(_smileyManager.get());
	wireChatWindow(win);
	win->addOrSelectChat(resolved);
	_separateWindows.insert(resolved, win);
	connect(win, &QObject::destroyed, this, [this, resolved] {
		_separateWindows.remove(resolved);
	});

	win->show();
	win->raise();
	win->activateWindow();
	return win;
}

ChatWindow *Shell::openChatAtMessage(const ChatKey &chat, MessageKey msgId) {
	ChatWindow *win = openChat(chat);
	if (win && msgId != 0) {
		win->jumpToMessage(win->activeChatKey(), msgId);
	}
	return win;
}

void Shell::showPeerInfo(PeerKey peerId) {
	if (!_backend || peerId == 0) return;
	auto *dlg = new PeerInfoDialog(peerId, _backend, _contactList.get());
	dlg->setAttribute(Qt::WA_DeleteOnClose, true);
	connect(dlg, &PeerInfoDialog::openChatRequested, this, [this](const ChatKey &chat) {
		openChat(chat);
	});
	connect(dlg, &PeerInfoDialog::goToMessageRequested, this, [this](const ChatKey &chat, MessageKey msgId) {
		openChatAtMessage(chat, msgId);
	});
	connect(dlg, &PeerInfoDialog::openPeerInfoRequested, this, &Shell::showPeerInfo);
	dlg->show();
	dlg->raise();
	dlg->activateWindow();
}

void Shell::showGlobalSearch() {
	if (!_backend) return;
	auto *dlg = new GlobalSearchDialog(_backend, _contactList.get());
	dlg->setAttribute(Qt::WA_DeleteOnClose, true);
	connect(dlg, &GlobalSearchDialog::openChatRequested, this, [this](const ChatKey &chat) {
		openChat(chat);
	});
	connect(dlg, &GlobalSearchDialog::openPeerInfoRequested, this, &Shell::showPeerInfo);
	dlg->show();
	dlg->raise();
	dlg->activateWindow();
}

void Shell::showPreferences(int sectionIndex, int subTabIndex, QWidget *parentOverride) {
	_settings.defaultChatMode = _chatMode;
	_settings.compactMode = _compactMode;
	if (_backend) {
		_backend->populateCoreSettings(_settings);
		_settings.ghostModeActive = _backend->ghostModeActive();
	}
	QWidget *parentWidget = parentOverride
		? parentOverride
		: ((_contactList && _contactList->isVisible()) ? static_cast<QWidget*>(_contactList.get()) : nullptr);
	auto *dlg = new PreferencesDialog(_settings, _backend, parentWidget);
	dlg->setAttribute(Qt::WA_DeleteOnClose, true);
	dlg->selectSection(sectionIndex >= 0 ? sectionIndex : PreferencesDialog::SecGram2k, subTabIndex);
	connect(dlg, &PreferencesDialog::settingsApplied, this, [this](const SettingsSnapshot &next) {
		const QSize savedClSize = _settings.contactListSize;
		const QSize savedChatSize = _settings.chatWindowSize;
		const bool savedPrompted = _settings.packSetupPrompted;
		const qint64 savedLastCheck = _settings.lastUpdateCheckEpoch;
		const QString savedSkipped = _settings.skippedUpdateVersion;
		_settings = next;
		_settings.contactListSize = savedClSize;
		_settings.chatWindowSize = savedChatSize;
		_settings.packSetupPrompted = savedPrompted;
		_settings.lastUpdateCheckEpoch = savedLastCheck;
		_settings.skippedUpdateVersion = savedSkipped;
		if (_updateManager) {
			_updateManager->setFeedUrl(_settings.updateFeedUrl);
		}
		setChatMode(next.defaultChatMode);
		setCompactMode(next.compactMode);
		setSendOnEnter(next.sendOnEnter);
		syncSoundPolicy();
		syncSmileyOptionsToChats();
		if (_contactList) {
			_contactList->setShowOffline(next.showOfflineContacts);
		}
		if (_backend) {
			_backend->applyCoreSettings(_settings);
			if (_backend->ghostModeActive() != next.ghostModeActive) {
				_backend->setSelfStatus(next.ghostModeActive ? OnlineStatus::Invisible : OnlineStatus::Online);
			}
		}
		saveSettings();
	});
	connect(dlg, &PreferencesDialog::packSetupRequested, this, &Shell::showPackSetup);
	connect(dlg, &PreferencesDialog::checkUpdatesRequested, this, [this] { showUpdates(true); });
	connect(dlg, &PreferencesDialog::previewSoundRequested, this, [this](SoundEvent ev) {
		if (_soundManager) {
			_soundManager->play(ev, true);
		}
	});
	connect(dlg, &PreferencesDialog::previewIncomingVariantRequested, this, [this](bool useUhOh) {
		if (_soundManager) {
			_soundManager->playIncomingVariant(useUhOh, true);
		}
	});
	connect(dlg, &PreferencesDialog::openNativeTelegramSettingsRequested, this, [this] {
		if (_backend) _backend->openNativeSettings();
	});
	connect(dlg, &PreferencesDialog::openNativeSectionRequested, this, [this](const QString &sec) {
		if (_backend) _backend->openNativeSettingsSection(sec);
	});
	dlg->show();
	dlg->raise();
	dlg->activateWindow();
}

void Shell::showHistory(PeerKey peerId, bool focusSearch) {
	if (!_backend) return;
	if (_historyDialog) {
		if (peerId != 0) {
			_historyDialog->selectPeer(peerId);
		}
		_historyDialog->show();
		_historyDialog->raise();
		_historyDialog->activateWindow();
		if (focusSearch) {
			_historyDialog->focusSearchInput();
		}
		return;
	}
	auto *dlg = new MessageHistoryDialog(
		_backend,
		peerId,
		nullptr,
		_smileyManager.get(),
		_settings.renderEmojiAsKoloboks);
	dlg->setAttribute(Qt::WA_DeleteOnClose, true);
	connect(dlg, &MessageHistoryDialog::jumpToChatMessageRequested, this, [this](PeerKey pid, MessageKey mid) {
		openChatAtMessage(ChatKey{ pid, 0 }, mid);
	});
	_historyDialog = dlg;
	dlg->show();
	dlg->raise();
	dlg->activateWindow();
	if (focusSearch) {
		dlg->focusSearchInput();
	}
}

void Shell::showPackSetup() {
	if (!_packManager) return;
	if (_packSetupDialog) {
		_packSetupDialog->show();
		_packSetupDialog->raise();
		_packSetupDialog->activateWindow();
		return;
	}
	auto *dlg = new PackSetupDialog(_packManager.get(), _soundManager.get(), _contactList.get());
	dlg->setAttribute(Qt::WA_DeleteOnClose, true);
	connect(dlg, &PackSetupDialog::incomingSoundVariantChanged, this, [this](bool useUhOh) {
		_settings.soundUseUhOh = useUhOh;
		syncSoundPolicy();
		saveSettings();
	});
	_packSetupDialog = dlg;
	dlg->show();
	dlg->raise();
	dlg->activateWindow();
}

void Shell::maybePromptFirstRunPackSetup() {
	if (_settings.packSetupPrompted || !_packManager) {
		return;
	}
	const auto st = _packManager->status();
	_settings.packSetupPrompted = true;
	saveSettings();
	if (!st.skinInstalled || !st.smiliesInstalled || !st.soundsInstalled) {
		showPackSetup();
	}
}

void Shell::showUpdates(bool triggerCheck) {
	if (!_updateManager) return;
	if (_updateDialog) {
		_updateDialog->show();
		_updateDialog->raise();
		_updateDialog->activateWindow();
	} else {
		auto *dlg = new UpdateDialog(_updateManager.get(), _contactList.get());
		dlg->setAttribute(Qt::WA_DeleteOnClose, true);
		connect(dlg, &UpdateDialog::skipVersionRequested, this, [this](const QString &ver) {
			_settings.skippedUpdateVersion = ver;
			saveSettings();
		});
		_updateDialog = dlg;
		dlg->show();
		dlg->raise();
		dlg->activateWindow();
	}
	const auto st = _updateManager->state();
	if (triggerCheck
		&& !_updateManager->isBusy()
		&& st != UpdateManager::State::UpdateAvailable
		&& st != UpdateManager::State::ReadyToInstall) {
		_updateManager->checkForUpdates(true);
	}
}

void Shell::maybeAutoCheckUpdates() {
	if (!_settings.autoCheckUpdates || !_updateManager || _updateManager->isBusy()) {
		return;
	}
	if (_backend && !_backend->isLiveTelegram() && _settings.updateFeedUrl.isEmpty()) {
		return;
	}
	const qint64 now = QDateTime::currentSecsSinceEpoch();
	constexpr qint64 kAutoCheckIntervalSec = 12LL * 3600LL;
	if (_settings.lastUpdateCheckEpoch > 0 && (now - _settings.lastUpdateCheckEpoch) < kAutoCheckIntervalSec) {
		return;
	}
	_settings.lastUpdateCheckEpoch = now;
	saveSettings();
	_updateManager->checkForUpdates(false);
}

bool Shell::handleProxyLink(const QString &urlStr, QWidget *parentOverride) {
	const auto parsed = ProxyConfirmDialog::parseProxyUrl(urlStr);
	if (!parsed.has_value()) {
		return false;
	}
	promptApplyProxy(*parsed, parentOverride);
	return true;
}

void Shell::promptApplyProxy(const ProxyServerItem &item, QWidget *parentOverride) {
	QWidget *parentWidget = parentOverride
		? parentOverride
		: ((_contactList && _contactList->isVisible()) ? static_cast<QWidget*>(_contactList.get()) : nullptr);
	auto *dlg = new ProxyConfirmDialog(item, parentWidget);
	dlg->setAttribute(Qt::WA_DeleteOnClose, true);
	connect(dlg, &QDialog::accepted, this, [this, item] {
		if (_backend) {
			_backend->addOrSelectProxy(item);
		}
		showPopup(
			ChatKey{},
			QStringLiteral("Прокси подключён"),
			QStringLiteral("Подключён прокси %1:%2").arg(item.host).arg(item.port),
			true);
	});
	dlg->show();
	dlg->raise();
	dlg->activateWindow();
}

void Shell::showLoginWindow() {
	auto *win = new LoginWindow();
	win->setAttribute(Qt::WA_DeleteOnClose, true);
	connect(win, &LoginWindow::demoLoginAccepted, win, &QWidget::close);
	win->show();
	win->raise();
	win->activateWindow();
}

void Shell::showPopup(const ChatKey &chat, const QString &senderName, const QString &text, bool autoHide) {
	if (!_popup) return;
	_popup->showNotification(chat, senderName, text, autoHide);
}

} // namespace Gram2k
