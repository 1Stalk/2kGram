#include "nostalgy/ui/login_window.h"

#include "nostalgy/ui/theme.h"
#include "nostalgy/ui/widgets.h"

#include <QtCore/QCryptographicHash>
#include <QtGui/QLinearGradient>
#include <QtGui/QPainter>
#include <QtWidgets/QFrame>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QVBoxLayout>

namespace Nostalgy {
namespace {

// Deterministic visual QR matrix widget (renders a crisp 25x25 QR-style finder+data pattern
// until real Telegram QR bitmap from lib_qr is plugged in via bridge)
class QrMatrixWidget : public QWidget {
public:
	explicit QrMatrixWidget(QWidget *parent = nullptr) : QWidget(parent) {
		setFixedSize(164, 164);
	}

	void setData(const QString &payload) {
		_realQr = QImage();
		_hash = QCryptographicHash::hash(payload.toUtf8(), QCryptographicHash::Sha256);
		update();
	}

	void setQrImage(const QImage &image) {
		_realQr = image;
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override {
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing, false);
		p.fillRect(rect(), Qt::white);
		p.setPen(QColor(0xA0, 0xA0, 0xA0));
		p.drawRect(rect().adjusted(0, 0, -1, -1));

		if (!_realQr.isNull()) {
			const int pad = 10;
			const int side = qMin(width(), height()) - pad * 2;
			const QImage scaled = _realQr.scaled(side, side, Qt::KeepAspectRatio, Qt::FastTransformation);
			const int x = (width() - scaled.width()) / 2;
			const int y = (height() - scaled.height()) / 2;
			p.drawImage(x, y, scaled);
			return;
		}

		constexpr int N = 25;
		constexpr int cell = 5;
		const int offX = (width() - N * cell) / 2;
		const int offY = (height() - N * cell) / 2;

		const auto drawFinder = [&](int gx, int gy) {
			p.fillRect(offX + gx * cell, offY + gy * cell, 7 * cell, 7 * cell, Qt::black);
			p.fillRect(offX + (gx + 1) * cell, offY + (gy + 1) * cell, 5 * cell, 5 * cell, Qt::white);
			p.fillRect(offX + (gx + 2) * cell, offY + (gy + 2) * cell, 3 * cell, 3 * cell, Qt::black);
		};
		drawFinder(0, 0);
		drawFinder(N - 7, 0);
		drawFinder(0, N - 7);

		const auto inFinder = [&](int x, int y) {
			return (x < 8 && y < 8) || (x >= N - 8 && y < 8) || (x < 8 && y >= N - 8);
		};

		const QByteArray h = _hash.isEmpty()
			? QCryptographicHash::hash("NostalgyGram", QCryptographicHash::Sha256)
			: _hash;

		for (int y = 0; y < N; ++y) {
			for (int x = 0; x < N; ++x) {
				if (inFinder(x, y)) continue;
				// Center badge clearance
				if (x >= 10 && x <= 14 && y >= 10 && y <= 14) continue;
				const int idx = (y * N + x);
				const unsigned char byte = static_cast<unsigned char>(h[idx % h.size()]);
				const bool bit = ((byte >> ((x + y) & 7)) ^ ((x * 7 + y * 13) & 1)) & 1;
				if (bit) {
					p.fillRect(offX + x * cell, offY + y * cell, cell, cell, Qt::black);
				}
			}
		}

		// Classic mini QIP/NostalgyGram badge in center of QR
		const QPixmap logo = Theme::iconPixmap(Theme::IconId::AppLogo, 18);
		p.fillRect(offX + 10 * cell - 1, offY + 10 * cell - 1, 5 * cell + 2, 5 * cell + 2, Qt::white);
		p.drawPixmap(offX + 10 * cell + 3, offY + 10 * cell + 3, logo);
	}

private:
	QImage _realQr;
	QByteArray _hash;
};

class LoginBannerHeader : public QWidget {
public:
	explicit LoginBannerHeader(QWidget *parent = nullptr) : QWidget(parent) {
		setFixedHeight(62);
	}

protected:
	void paintEvent(QPaintEvent *) override {
		QPainter p(this);
		QLinearGradient bg(0, 0, width(), 0);
		bg.setColorAt(0.0, Theme::Colors::ListGradLeft);
		bg.setColorAt(1.0, Theme::Colors::ChatGradRight);
		p.fillRect(rect(), bg);

		p.setPen(QColor(0xB8, 0xCC, 0xE4));
		p.drawLine(0, height() - 1, width(), height() - 1);

		const QPixmap logo = Theme::iconPixmap(Theme::IconId::AppLogoLarge, 44);
		p.drawPixmap(12, 9, logo);

		p.setPen(Theme::Colors::GroupName);
		p.setFont(Theme::uiFont(11, true));
		p.drawText(QRect(66, 10, width() - 76, 22), Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("NostalgyGram"));

		p.setPen(QColor(0x33, 0x4E, 0x68));
		p.setFont(Theme::uiFont(8, false));
		p.drawText(QRect(66, 32, width() - 76, 18), Qt::AlignVCenter | Qt::AlignLeft,
			QStringLiteral("Вход в учётную запись Telegram (AyuGram Core)"));
	}
};

} // namespace

LoginWindow::LoginWindow(QWidget *parent)
: QWidget(parent, Qt::Window) {
	setupUi();
}

void LoginWindow::setupUi() {
	setObjectName(QStringLiteral("NostalgyLoginWindow"));
	setWindowTitle(QStringLiteral("NostalgyGram — Вход в Telegram"));
	setWindowIcon(Theme::icon(Theme::IconId::AppLogo));
	setFixedSize(372, 420);
	setFont(Theme::uiFont(8, false));
	Theme::forceLightTitleBar(this);

	setStyleSheet(QStringLiteral(
		"QWidget#NostalgyLoginWindow { background: #F0F0F0; color: #000000; }"
		"QGroupBox { color: #000000; font-weight: bold; border: 1px solid #C0C0C0; margin-top: 8px; padding-top: 6px; }"
		"QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }"
		"QLabel { color: #000000; font-family: 'Tahoma'; font-size: 8pt; }"
		"QLineEdit { background: #FFFFFF; color: #000000; border: 1px solid #A0A0A0; padding: 3px 6px; font-family: 'Tahoma'; font-size: 9pt; }"
		"QLineEdit:focus { border: 1px solid #357EC9; }"
	));

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(0, 0, 0, 0);
	root->setSpacing(0);

	root->addWidget(new LoginBannerHeader(this));

	auto *contentWrap = new QWidget(this);
	auto *contentLay = new QVBoxLayout(contentWrap);
	contentLay->setContentsMargins(10, 8, 10, 8);
	contentLay->setSpacing(6);

	_pages = new QStackedWidget(contentWrap);
	_pages->addWidget(buildQrPage());
	_pages->addWidget(buildPhonePage());
	_pages->addWidget(buildCodePage());
	_pages->addWidget(buildPasswordPage());
	contentLay->addWidget(_pages, 1);

	_statusLabel = new QLabel(contentWrap);
	_statusLabel->setFixedHeight(16);
	_statusLabel->setAlignment(Qt::AlignCenter);
	contentLay->addWidget(_statusLabel);

	// Bottom utility strip (Proxy button + version tag)
	auto *sep = new QFrame(contentWrap);
	sep->setFrameShape(QFrame::HLine);
	sep->setFrameShadow(QFrame::Sunken);
	contentLay->addWidget(sep);

	auto *foot = new QHBoxLayout();
	foot->setSpacing(6);

	auto *btnProxy = new QipActionButton(QStringLiteral("Прокси / Сеть"), contentWrap);
	btnProxy->setFixedWidth(116);
	btnProxy->setIcon(Theme::icon(Theme::IconId::Preferences));
	connect(btnProxy, &QPushButton::clicked, this, &LoginWindow::proxySettingsRequested);
	foot->addWidget(btnProxy);

	foot->addStretch(1);

	auto *verLbl = new QLabel(QStringLiteral("QIP 2005 Skin • AyuGram"), contentWrap);
	verLbl->setStyleSheet(QStringLiteral("QLabel { color: #666666; font-size: 7.5pt; }"));
	foot->addWidget(verLbl);

	contentLay->addLayout(foot);
	root->addWidget(contentWrap, 1);
}

QWidget *LoginWindow::buildQrPage() {
	auto *page = new QWidget(this);
	auto *lay = new QVBoxLayout(page);
	lay->setContentsMargins(0, 0, 0, 0);
	lay->setSpacing(8);

	auto *box = new QGroupBox(QStringLiteral("Быстрый вход по QR-коду"), page);
	auto *boxLay = new QVBoxLayout(box);
	boxLay->setContentsMargins(12, 12, 12, 10);
	boxLay->setSpacing(8);

	auto *qrHolder = new QHBoxLayout();
	qrHolder->addStretch(1);
	auto *qr = new QrMatrixWidget(box);
	qr->setData(_qrPayload);
	_qrCanvas = qr;
	qrHolder->addWidget(qr);
	qrHolder->addStretch(1);
	boxLay->addLayout(qrHolder);

	auto *steps = new QLabel(
		QStringLiteral(
			"1. Откройте Telegram на телефоне\n"
			"2. Настройки → Устройства → Подключить устройство\n"
			"3. Наведите камеру на этот QR-код"),
		box);
	steps->setAlignment(Qt::AlignLeft);
	steps->setStyleSheet(QStringLiteral("QLabel { color: #202020; line-height: 1.3; }"));
	boxLay->addWidget(steps);

	lay->addWidget(box, 1);

	auto *btnRow = new QHBoxLayout();
	btnRow->setSpacing(6);

	auto *btnPhone = new QipBarButton(page);
	btnPhone->setText(QStringLiteral("Войти по номеру телефона"));
	btnPhone->setIcon(Theme::icon(Theme::IconId::UserInfo));
	connect(btnPhone, &QPushButton::clicked, this, [this] { setStep(Step::Phone); });
	btnRow->addWidget(btnPhone, 1);

	lay->addLayout(btnRow);
	return page;
}

QWidget *LoginWindow::buildPhonePage() {
	auto *page = new QWidget(this);
	auto *lay = new QVBoxLayout(page);
	lay->setContentsMargins(0, 0, 0, 0);
	lay->setSpacing(8);

	auto *box = new QGroupBox(QStringLiteral("Вход по номеру телефона"), page);
	auto *boxLay = new QVBoxLayout(box);
	boxLay->setContentsMargins(12, 16, 12, 12);
	boxLay->setSpacing(8);

	auto *desc = new QLabel(
		QStringLiteral("Введите номер телефона в международном формате.\nКод подтверждения придёт в Telegram или по SMS."),
		box);
	desc->setWordWrap(true);
	boxLay->addWidget(desc);

	auto *lbl = new QLabel(QStringLiteral("Номер телефона:"), box);
	boxLay->addWidget(lbl);

	_phoneEdit = new QLineEdit(box);
	_phoneEdit->setPlaceholderText(QStringLiteral("+7 999 123-45-67"));
	_phoneEdit->setFixedHeight(26);
	boxLay->addWidget(_phoneEdit);

	boxLay->addStretch(1);
	lay->addWidget(box, 1);

	auto *btnRow = new QHBoxLayout();
	btnRow->setSpacing(6);

	auto *btnBack = new QipActionButton(QStringLiteral("← По QR-коду"), page);
	btnBack->setFixedWidth(112);
	connect(btnBack, &QPushButton::clicked, this, [this] { setStep(Step::QrCode); });
	btnRow->addWidget(btnBack);

	btnRow->addStretch(1);

	auto *btnNext = new QipBarButton(page);
	btnNext->setText(QStringLiteral("Далее →"));
	btnNext->setFixedWidth(110);
	const auto submitPhone = [this] {
		const QString phone = _phoneEdit->text().trimmed();
		if (phone.isEmpty()) {
			setStatusMessage(QStringLiteral("Введите номер телефона"), true);
			return;
		}
		_codePhoneHint->setText(QStringLiteral("Код отправлен на %1").arg(phone));
		Q_EMIT phoneSubmitted(phone);
		if (!_liveAuthMode) {
			setStep(Step::Code);
		}
	};
	connect(btnNext, &QPushButton::clicked, this, submitPhone);
	connect(_phoneEdit, &QLineEdit::returnPressed, this, submitPhone);
	btnRow->addWidget(btnNext);

	lay->addLayout(btnRow);
	return page;
}

QWidget *LoginWindow::buildCodePage() {
	auto *page = new QWidget(this);
	auto *lay = new QVBoxLayout(page);
	lay->setContentsMargins(0, 0, 0, 0);
	lay->setSpacing(8);

	auto *box = new QGroupBox(QStringLiteral("Код подтверждения"), page);
	auto *boxLay = new QVBoxLayout(box);
	boxLay->setContentsMargins(12, 16, 12, 12);
	boxLay->setSpacing(8);

	_codePhoneHint = new QLabel(QStringLiteral("Код отправлен в приложение Telegram"), box);
	_codePhoneHint->setWordWrap(true);
	boxLay->addWidget(_codePhoneHint);

	auto *lbl = new QLabel(QStringLiteral("Код из 5 цифр:"), box);
	boxLay->addWidget(lbl);

	_codeEdit = new QLineEdit(box);
	_codeEdit->setPlaceholderText(QStringLiteral("12345"));
	_codeEdit->setMaxLength(8);
	_codeEdit->setFixedHeight(26);
	boxLay->addWidget(_codeEdit);

	boxLay->addStretch(1);
	lay->addWidget(box, 1);

	auto *btnRow = new QHBoxLayout();
	auto *btnBack = new QipActionButton(QStringLiteral("← Назад"), page);
	btnBack->setFixedWidth(96);
	connect(btnBack, &QPushButton::clicked, this, [this] { setStep(Step::Phone); });
	btnRow->addWidget(btnBack);
	btnRow->addStretch(1);

	auto *btnNext = new QipBarButton(page);
	btnNext->setText(QStringLiteral("Подтвердить"));
	btnNext->setFixedWidth(116);
	const auto submitCode = [this] {
		const QString code = _codeEdit->text().trimmed();
		if (code.isEmpty()) {
			setStatusMessage(QStringLiteral("Введите код подтверждения"), true);
			return;
		}
		Q_EMIT codeSubmitted(code);
		if (!_liveAuthMode) {
			setStep(Step::Password2FA);
		}
	};
	connect(btnNext, &QPushButton::clicked, this, submitCode);
	connect(_codeEdit, &QLineEdit::returnPressed, this, submitCode);
	btnRow->addWidget(btnNext);
	lay->addLayout(btnRow);
	return page;
}

QWidget *LoginWindow::buildPasswordPage() {
	auto *page = new QWidget(this);
	auto *lay = new QVBoxLayout(page);
	lay->setContentsMargins(0, 0, 0, 0);
	lay->setSpacing(8);

	auto *box = new QGroupBox(QStringLiteral("Облачный пароль (2FA)"), page);
	auto *boxLay = new QVBoxLayout(box);
	boxLay->setContentsMargins(12, 16, 12, 12);
	boxLay->setSpacing(8);

	auto *desc = new QLabel(QStringLiteral("Аккаунт защищён облачным паролем.\nВведите пароль для завершения входа:"), box);
	desc->setWordWrap(true);
	boxLay->addWidget(desc);

	_passwordEdit = new QLineEdit(box);
	_passwordEdit->setEchoMode(QLineEdit::Password);
	_passwordEdit->setPlaceholderText(QStringLiteral("Облачный пароль"));
	_passwordEdit->setFixedHeight(26);
	boxLay->addWidget(_passwordEdit);

	_passwordHintLabel = new QLabel(QStringLiteral("Подсказка: не указана"), box);
	_passwordHintLabel->setStyleSheet(QStringLiteral("QLabel { color: #666666; }"));
	boxLay->addWidget(_passwordHintLabel);

	boxLay->addStretch(1);
	lay->addWidget(box, 1);

	auto *btnRow = new QHBoxLayout();
	auto *btnBack = new QipActionButton(QStringLiteral("← К QR-коду"), page);
	btnBack->setFixedWidth(104);
	connect(btnBack, &QPushButton::clicked, this, [this] { setStep(Step::QrCode); });
	btnRow->addWidget(btnBack);
	btnRow->addStretch(1);

	auto *btnLogin = new QipBarButton(page);
	btnLogin->setText(QStringLiteral("Войти"));
	btnLogin->setIcon(Theme::icon(Theme::IconId::StatusOnline));
	btnLogin->setFixedWidth(110);
	const auto submitPassword = [this] {
		const QString pwd = _passwordEdit->text();
		if (pwd.isEmpty()) {
			setStatusMessage(QStringLiteral("Введите облачный пароль"), true);
			return;
		}
		Q_EMIT passwordSubmitted(pwd);
		if (!_liveAuthMode) {
			Q_EMIT demoLoginAccepted();
		}
	};
	connect(btnLogin, &QPushButton::clicked, this, submitPassword);
	connect(_passwordEdit, &QLineEdit::returnPressed, this, submitPassword);
	btnRow->addWidget(btnLogin);
	lay->addLayout(btnRow);
	return page;
}

void LoginWindow::setLiveAuthMode(bool live) {
	_liveAuthMode = live;
}

void LoginWindow::setStep(Step step) {
	_pages->setCurrentIndex(static_cast<int>(step));
	setStatusMessage(QString());
	if (step == Step::Phone && _phoneEdit) {
		_phoneEdit->setFocus();
	} else if (step == Step::Code && _codeEdit) {
		_codeEdit->clear();
		_codeEdit->setFocus();
	} else if (step == Step::Password2FA && _passwordEdit) {
		_passwordEdit->clear();
		_passwordEdit->setFocus();
	}
	Q_EMIT stepChanged(step);
}

void LoginWindow::setQrPayload(const QString &tgLoginUrl) {
	_qrPayload = tgLoginUrl;
	if (auto *qr = static_cast<QrMatrixWidget*>(_qrCanvas)) {
		qr->setData(_qrPayload);
	}
}

void LoginWindow::setQrImage(const QImage &qrImage) {
	if (auto *qr = static_cast<QrMatrixWidget*>(_qrCanvas)) {
		qr->setQrImage(qrImage);
	}
}

void LoginWindow::setCodeHint(const QString &hint) {
	if (_codePhoneHint) {
		_codePhoneHint->setText(hint);
	}
}

void LoginWindow::setPasswordHint(const QString &hint) {
	_passwordHintLabel->setText(hint.isEmpty()
		? QStringLiteral("Подсказка: не указана")
		: QStringLiteral("Подсказка: %1").arg(hint));
}

void LoginWindow::setStatusMessage(const QString &message, bool isError) {
	_statusLabel->setText(message);
	_statusLabel->setStyleSheet(isError
		? QStringLiteral("QLabel { color: #B00000; font-weight: bold; }")
		: QStringLiteral("QLabel { color: #004080; }"));
}

} // namespace Nostalgy
