#pragma once

#include <QtGui/QImage>
#include <QtWidgets/QWidget>

class QLabel;
class QLineEdit;
class QStackedWidget;

namespace Nostalgy {

// QIP 2005 styled Telegram authentication window (QR <-> Phone -> Code -> 2FA Password)
class LoginWindow : public QWidget {
	Q_OBJECT

public:
	enum class Step {
		QrCode = 0,
		Phone = 1,
		Code = 2,
		Password2FA = 3,
	};

	explicit LoginWindow(QWidget *parent = nullptr);
	~LoginWindow() override = default;

	void setLiveAuthMode(bool live);
	void setStep(Step step);
	void setQrPayload(const QString &tgLoginUrl);
	void setQrImage(const QImage &qrImage);
	void setCodeHint(const QString &hint);
	void setPasswordHint(const QString &hint);
	void setStatusMessage(const QString &message, bool isError = false);

Q_SIGNALS:
	void stepChanged(Step step);
	void phoneSubmitted(const QString &phoneNumber);
	void codeSubmitted(const QString &code);
	void passwordSubmitted(const QString &password);
	void qrRefreshRequested();
	void proxySettingsRequested();
	void demoLoginAccepted();

private:
	void setupUi();
	QWidget *buildQrPage();
	QWidget *buildPhonePage();
	QWidget *buildCodePage();
	QWidget *buildPasswordPage();

	bool _liveAuthMode = false;
	QStackedWidget *_pages = nullptr;
	QWidget *_qrCanvas = nullptr;
	QString _qrPayload = QStringLiteral("tg://login?token=NostalgyDemoToken2026");

	QLineEdit *_phoneEdit = nullptr;
	QLineEdit *_codeEdit = nullptr;
	QLabel *_codePhoneHint = nullptr;
	QLineEdit *_passwordEdit = nullptr;
	QLabel *_passwordHintLabel = nullptr;
	QLabel *_statusLabel = nullptr;
};

} // namespace Nostalgy
