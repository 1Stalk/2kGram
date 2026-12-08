#include "nostalgy/bridge/host_controller.h"

#include "nostalgy/bridge/ayugram_backend.h"
#include "nostalgy/bridge/login_bridge.h"
#include "nostalgy/packs/sound_manager.h"
#include "nostalgy/shell/shell.h"
#include "nostalgy/ui/contact_list_window.h"
#include "nostalgy/ui/preferences_dialog.h"
#include "nostalgy/ui/theme.h"

#include "boxes/connection_box.h"
#include "boxes/language_box.h"
#include "ui/layers/box_content.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "history/history.h"
#include "history/history_item.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "mainwindow.h"
#include "settings/sections/settings_local_passcode.h"
#include "settings/sections/settings_privacy_security.h"
#include "storage/storage_domain.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtWidgets/QMenu>

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Nostalgy {

HostController::HostController(QObject *parent)
: QObject(parent) {
	Theme::applyLightAppTheme();
	discoverSkinAssets();

	_backend = std::make_unique<AyuGramBackend>(this);
	_backend->setNativeSettingsHandler([this] {
		_showingNativeSettings = true;
		syncHostVisibility();
		if (const auto wnd = Core::App().activePrimaryWindow()) {
			wnd->widget()->show();
			wnd->widget()->raise();
			wnd->widget()->activateWindow();
			wnd->showSettings();
		}
	});
	_backend->setNativeSettingsSectionHandler([this](const QString &sectionKey) {
		_showingNativeSettings = true;
		syncHostVisibility();
		if (const auto wnd = Core::App().activePrimaryWindow()) {
			wnd->widget()->show();
			wnd->widget()->raise();
			wnd->widget()->activateWindow();
			if (const auto ctrl = wnd->sessionController()) {
				if (sectionKey == QStringLiteral("passcode")) {
					const bool has = ctrl->session().domain().local().hasLocalPasscode();
					ctrl->showSettings(has ? Settings::LocalPasscodeManageId() : Settings::LocalPasscodeCreateId());
					return;
				}
				if (sectionKey == QStringLiteral("cloud_password")) {
					ctrl->showSettings(Settings::PrivacySecurityId());
					return;
				}
				if (sectionKey == QStringLiteral("language")) {
					static auto Guard = base::binary_guard();
					Guard = LanguageBox::Show(ctrl);
					return;
				}
			}
			wnd->showSettings();
		}
	});

	const QString settingsIni = QDir::cleanPath(cWorkingDir() + QStringLiteral("tdata/nostalgy.ini"));
	_shell = std::make_unique<Shell>(_backend.get(), settingsIni, this);
	if (auto *snd = _shell->soundManager()) {
		snd->setPlaybackHandler([this](const QString &filePath) {
			if (_backend) {
				_backend->playLocalSoundFile(filePath);
			}
		});
	}
	connect(_shell.get(), &Shell::quitRequested, this, [] {
		Core::Quit();
	});

	_login = std::make_unique<LoginBridge>(this);
	connect(_login.get(), &LoginBridge::proxySettingsRequested, this, [this] {
		if (_shell) {
			_shell->showPreferences(PreferencesDialog::SecAdvanced, 0, primaryWidget());
		}
	});
}

HostController::~HostController() = default;

void HostController::discoverSkinAssets() {
	const QString appDir = QCoreApplication::applicationDirPath();
	const QStringList candidates = {
		QDir::cleanPath(cWorkingDir() + QStringLiteral("tdata/nostalgy_packs/active/skin")),
		QDir::cleanPath(appDir + QStringLiteral("/nostalgy_skin")),
		QDir::cleanPath(appDir + QStringLiteral("/../../../refs/qip2010/assets/skin_qip2005")),
		QDir::cleanPath(appDir + QStringLiteral("/../../refs/qip2010/assets/skin_qip2005")),
		QString::fromLocal8Bit(qgetenv("NOSTALGY_SKIN_DIR")),
	};
	for (const auto &dir : candidates) {
		if (!dir.isEmpty() && QDir(dir).exists() && QFile::exists(QDir(dir).filePath(QStringLiteral("res_0003.png")))) {
			Theme::setSkinAssetsDir(dir);
			break;
		}
	}
}

void HostController::start() {
	setSession(Core::App().maybePrimarySession());
}

void HostController::setSession(Main::Session *session) {
	_showingNativeSettings = false;
	_backend->setSession(session);
	syncHostVisibility();
}

bool HostController::shouldHideMainWindow() const {
	if (!_enabled || _showingNativeSettings) {
		return false;
	}
	if (Core::App().passcodeLocked()) {
		return false;
	}
	return true;
}

void HostController::syncHostVisibility() {
	if (shouldHideMainWindow()) {
		if (const auto wnd = Core::App().activePrimaryWindow()) {
			wnd->widget()->hide();
		}
		if (_backend && _backend->session() != nullptr) {
			if (_login) {
				_login->stop();
			}
			_shell->showContactList();
		} else {
			_shell->hideAllWindows();
			if (_login) {
				_login->start(&Core::App().domain().active());
			}
		}
	} else {
		_shell->hideAllWindows();
		if (_login) {
			_login->hide();
		}
		if (const auto wnd = Core::App().activePrimaryWindow()) {
			wnd->widget()->show();
			wnd->widget()->raise();
		}
	}
}

bool HostController::hasActiveWindow() const {
	if (!_enabled) return false;
	if (_shell && _shell->hasActiveWindow()) {
		return true;
	}
	return _login && _login->isVisible();
}

bool HostController::isActiveForTrayMenu() const {
	if (!_enabled) return false;
	if (_backend && _backend->session() == nullptr) {
		return _login && _login->isVisible();
	}
	if (_shell) {
		if (auto *cl = _shell->contactListWindow()) {
			if (cl->isVisible() && !cl->isMinimized()) {
				return true;
			}
		}
		return _shell->hasActiveWindow();
	}
	return false;
}

QWidget *HostController::primaryWidget() const {
	if (!_enabled) {
		return nullptr;
	}
	if (_backend && _backend->session() != nullptr) {
		return _shell ? _shell->contactListWindow() : nullptr;
	}
	return _login ? _login->windowWidget() : nullptr;
}

void HostController::activate() {
	_showingNativeSettings = false;
	if (shouldHideMainWindow()) {
		if (_backend && _backend->session() != nullptr) {
			_shell->activateAllWindows();
		} else if (_login) {
			_login->start(&Core::App().domain().active());
		}
	}
}

void HostController::hideToTray() {
	if (_shell) {
		_shell->hideAllWindows();
	}
	if (_login) {
		_login->hide();
	}
}

void HostController::openChat(not_null<History*> history, MsgId messageId) {
	if (!shouldHideMainWindow() || !_backend || !_backend->session()) {
		return;
	}
	const auto peerId = static_cast<PeerKey>(history->peer->id.value);
	MessageKey topicRootId = 0;
	if (history->peer->isForum() && messageId != 0) {
		if (const auto item = history->owner().message(history->peer, messageId)) {
			topicRootId = item->topicRootId().bare;
		}
	}
	_shell->openChat(ChatKey{ peerId, topicRootId });
}

bool HostController::handleLocalUrl(const QString &url) {
	if (!_enabled || !_shell) {
		return false;
	}
	return _shell->handleProxyLink(url, primaryWidget());
}

bool HostController::showTrayContextMenu(const QPoint &globalPos) {
	if (!_enabled) {
		return false;
	}

	_trayMenu = std::make_unique<QMenu>();
	_trayMenu->setStyleSheet(Theme::popupMenuStyleSheet());
	_trayMenu->setFont(Theme::uiFont(8, false));

	const bool loggedIn = (_backend && _backend->session() != nullptr);
	const bool active = isActiveForTrayMenu();

	if (_showingNativeSettings) {
		auto *actReturn = _trayMenu->addAction(
			Theme::icon(Theme::IconId::AppLogo),
			QStringLiteral("Вернуться в интерфейс QIP"));
		connect(actReturn, &QAction::triggered, this, [this] {
			_showingNativeSettings = false;
			syncHostVisibility();
		});
	} else {
		auto *actToggle = _trayMenu->addAction(
			Theme::icon(Theme::IconId::AppLogo),
			active ? QStringLiteral("Свернуть в трей") : QStringLiteral("Открыть NostalgyGram"));
		connect(actToggle, &QAction::triggered, this, [this, active] {
			if (active) {
				hideToTray();
			} else {
				activate();
			}
		});
	}

	if (loggedIn) {
		_trayMenu->addSeparator();

		auto *statusMenu = _trayMenu->addMenu(
			Theme::icon(Theme::statusIconId(_backend->selfStatus())),
			QStringLiteral("Статус: %1").arg(Theme::statusLabelRu(_backend->selfStatus())));
		statusMenu->setStyleSheet(Theme::popupMenuStyleSheet());
		statusMenu->setFont(Theme::uiFont(8, false));

		const QVector<OnlineStatus> statuses = {
			OnlineStatus::Online,
			OnlineStatus::FreeForChat,
			OnlineStatus::Away,
			OnlineStatus::NotAvailable,
			OnlineStatus::Occupied,
			OnlineStatus::DoNotDisturb,
			OnlineStatus::Invisible,
			OnlineStatus::InvisibleForAll,
		};
		for (OnlineStatus st : statuses) {
			auto *actSt = statusMenu->addAction(
				Theme::icon(Theme::statusIconId(st)),
				Theme::statusLabelRu(st));
			actSt->setCheckable(true);
			actSt->setChecked(_backend->selfStatus() == st);
			connect(actSt, &QAction::triggered, this, [this, st] {
				_backend->setSelfStatus(st);
			});
		}

		const bool ghost = _backend->ghostModeActive();
		auto *actGhost = _trayMenu->addAction(
			Theme::icon(ghost ? Theme::IconId::PrivacyEyeGhost : Theme::IconId::PrivacyEyeNormal),
			ghost ? QStringLiteral("Выключить Ghost Mode") : QStringLiteral("Включить Ghost Mode"));
		connect(actGhost, &QAction::triggered, this, [this, ghost] {
			_backend->setSelfStatus(ghost ? OnlineStatus::Online : OnlineStatus::Invisible);
		});

		const bool notifyOn = Core::App().settings().desktopNotify();
		auto *actNotify = _trayMenu->addAction(
			Theme::icon(notifyOn ? Theme::IconId::SoundToggle : Theme::IconId::SoundMuted),
			notifyOn ? QStringLiteral("Отключить уведомления") : QStringLiteral("Включить уведомления"));
		connect(actNotify, &QAction::triggered, this, [notifyOn] {
			Core::App().settings().setDesktopNotify(!notifyOn);
			Core::App().saveSettingsDelayed();
		});

		_trayMenu->addSeparator();

		auto *actPrefs = _trayMenu->addAction(
			Theme::icon(Theme::IconId::Preferences),
			QStringLiteral("Настройки NostalgyGram..."));
		connect(actPrefs, &QAction::triggered, this, [this] {
			activate();
			_shell->showPreferences();
		});

		auto *actUpdates = _trayMenu->addAction(
			Theme::icon(Theme::IconId::AppLogo),
			QStringLiteral("Проверить обновления..."));
		connect(actUpdates, &QAction::triggered, this, [this] {
			activate();
			_shell->showUpdates(true);
		});

		auto *actNative = _trayMenu->addAction(
			Theme::icon(Theme::IconId::AboutOrMenu),
			QStringLiteral("Нативные настройки Telegram..."));
		connect(actNative, &QAction::triggered, this, [this] {
			_backend->openNativeSettings();
		});
	}

	_trayMenu->addSeparator();

	auto *actQuit = _trayMenu->addAction(
		Theme::icon(Theme::IconId::CloseBtn),
		QStringLiteral("Выход"));
	connect(actQuit, &QAction::triggered, this, [] {
		Core::Quit();
	});

#ifdef Q_OS_WIN
	// Ensure clicking anywhere outside dismisses the popup menu immediately on Windows.
	if (const WId wid = _trayMenu->winId()) {
		SetForegroundWindow(reinterpret_cast<HWND>(wid));
	}
#endif
	_trayMenu->popup(globalPos);
	return true;
}

} // namespace Nostalgy
