#pragma once

#include <QtCore/QObject>
#include <QtCore/QPoint>
#include <memory>

class History;
class QMenu;
class QWidget;

namespace Main {
class Session;
} // namespace Main

namespace Nostalgy {

class AyuGramBackend;
class LoginBridge;
class Shell;

// Top-level coordinator owned by Core::Application.
// Manages the "Parallel Shell + Hidden Host" lifecycle with minimal upstream hooks.
class HostController final : public QObject {
	Q_OBJECT

public:
	explicit HostController(QObject *parent = nullptr);
	~HostController() override;

	void start();
	void setSession(Main::Session *session);

	[[nodiscard]] bool enabled() const { return _enabled; }
	[[nodiscard]] bool shouldHideMainWindow() const;
	[[nodiscard]] bool hasActiveWindow() const;
	[[nodiscard]] bool isActiveForTrayMenu() const;
	[[nodiscard]] QWidget *primaryWidget() const;

	void activate();
	void hideToTray();
	void openChat(not_null<History*> history, MsgId messageId = 0);
	bool handleLocalUrl(const QString &url);
	bool showTrayContextMenu(const QPoint &globalPos);

private:
	void discoverSkinAssets();
	void syncHostVisibility();

	bool _enabled = true;
	bool _showingNativeSettings = false;
	std::unique_ptr<AyuGramBackend> _backend;
	std::unique_ptr<Shell> _shell;
	std::unique_ptr<LoginBridge> _login;
	std::unique_ptr<QMenu> _trayMenu;
};

} // namespace Nostalgy
