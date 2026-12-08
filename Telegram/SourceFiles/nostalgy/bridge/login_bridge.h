#pragma once

#include "nostalgy/ui/login_window.h"

#include "base/timer.h"
#include "core/core_cloud_password.h"
#include "mtproto/sender.h"
#include "rpl/lifetime.h"

#include <QtCore/QObject>
#include <memory>

namespace Main {
class Account;
} // namespace Main

namespace Nostalgy {

class LoginBridge final : public QObject {
	Q_OBJECT

public:
	explicit LoginBridge(QObject *parent = nullptr);
	~LoginBridge() override;

	void start(not_null<Main::Account*> account);
	void stop();

	[[nodiscard]] bool isVisible() const;
	[[nodiscard]] QWidget *windowWidget() const { return _window.get(); }
	void activate();
	void hide();

Q_SIGNALS:
	void proxySettingsRequested();

private:
	void requestQrToken();
	void handleQrTokenResult(const MTPauth_LoginToken &result);
	void handleQrTokenError(const MTP::Error &error);
	void importQrTokenToDc(MTP::DcId dcId, const QByteArray &token);
	void checkUpdatesForLoginToken(const MTPUpdates &updates);
	void checkUpdateForLoginToken(const MTPUpdate &update);

	void submitPhone(const QString &phoneRaw);
	void submitCode(const QString &code);
	void requestPasswordState(bool autoSubmitPendingHash = false);
	void submitPassword(const QString &password);
	void sendPasswordCheck();

	void finishAuthorization(const MTPauth_Authorization &auth);
	void createSessionFromUser(const MTPUser &user);
	void cancelActiveRequest();

	Main::Account *_account = nullptr;
	std::unique_ptr<MTP::Sender> _api;
	std::unique_ptr<LoginWindow> _window;

	mtpRequestId _requestId = 0;
	bool _forceQrRefresh = false;
	bool _qrPaused = false;
	bool _closingProgrammatically = false;
	base::Timer _qrRefreshTimer;

	QString _phone;
	QByteArray _phoneCodeHash;
	Core::CloudPasswordState _pwdState;
	bytes::vector _pendingPasswordHash;
	bool _retriedSrp = false;

	rpl::lifetime _accountLifetime;
};

} // namespace Nostalgy
