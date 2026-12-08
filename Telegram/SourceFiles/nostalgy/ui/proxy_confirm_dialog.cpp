#include "nostalgy/ui/proxy_confirm_dialog.h"

#include "nostalgy/ui/theme.h"
#include "nostalgy/ui/widgets.h"

#include <QtCore/QRegularExpression>
#include <QtCore/QUrl>
#include <QtCore/QUrlQuery>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

namespace Nostalgy {
namespace {

bool isValidMtprotoSecret(const QString &secret) {
	if (secret.isEmpty()) return false;
	static const QRegularExpression hexRe(QStringLiteral("^[0-9a-fA-F]+$"));
	if (hexRe.match(secret).hasMatch()) {
		const int len = secret.size();
		if (len == 32) return true;
		if (len == 34 && secret.startsWith(QStringLiteral("dd"), Qt::CaseInsensitive)) return true;
		if (len > 34 && (len % 2 == 0) && secret.startsWith(QStringLiteral("ee"), Qt::CaseInsensitive)) return true;
		return false;
	}
	// Base64URL secret (16+ decoded bytes)
	static const QRegularExpression b64Re(QStringLiteral("^[A-Za-z0-9_\\-]+=*$"));
	return secret.size() >= 21 && b64Re.match(secret).hasMatch();
}

QString proxyTypeDescription(const ProxyServerItem &item) {
	if (item.type == 1) return QStringLiteral("HTTP");
	if (item.type == 2) {
		if (item.passwordOrSecret.startsWith(QStringLiteral("dd"), Qt::CaseInsensitive) && item.passwordOrSecret.size() == 34) {
			return QStringLiteral("MTProto (padded / tg-ws-proxy)");
		}
		if (item.passwordOrSecret.startsWith(QStringLiteral("ee"), Qt::CaseInsensitive)) {
			return QStringLiteral("MTProto (Fake-TLS)");
		}
		return QStringLiteral("MTProto");
	}
	return QStringLiteral("SOCKS5");
}

} // namespace

bool ProxyConfirmDialog::isProxyUrl(const QString &rawLink) {
	return parseProxyUrl(rawLink).has_value();
}

std::optional<ProxyServerItem> ProxyConfirmDialog::parseProxyUrl(const QString &rawLink) {
	QString s = rawLink.trimmed();
	if (s.isEmpty()) return std::nullopt;

	// Allow pasting without trailing/leading whitespace or angle brackets
	if (s.startsWith(QLatin1Char('<')) && s.endsWith(QLatin1Char('>'))) {
		s = s.mid(1, s.size() - 2).trimmed();
	}

	const QUrl url(s);
	if (!url.isValid()) return std::nullopt;

	const QString scheme = url.scheme().toLower();
	const QString host = url.host().toLower();
	const QString path = url.path().toLower();

	int proxyType = -1; // 0=SOCKS5, 1=HTTP, 2=MTProto
	if (scheme == QStringLiteral("tg")) {
		if (host == QStringLiteral("proxy")) {
			proxyType = 2;
		} else if (host == QStringLiteral("socks")) {
			proxyType = 0;
		} else if (host == QStringLiteral("http")) {
			proxyType = 1;
		}
	} else if (scheme == QStringLiteral("http") || scheme == QStringLiteral("https")) {
		if (host == QStringLiteral("t.me")
			|| host == QStringLiteral("telegram.me")
			|| host == QStringLiteral("telegram.dog")) {
			if (path == QStringLiteral("/proxy") || path == QStringLiteral("/proxy/")) {
				proxyType = 2;
			} else if (path == QStringLiteral("/socks") || path == QStringLiteral("/socks/")) {
				proxyType = 0;
			}
		}
	}

	if (proxyType < 0) {
		return std::nullopt;
	}

	const QUrlQuery query(url);
	QString server;
	QString portStr;
	QString secret;
	QString user;
	QString pass;

	for (const auto &pair : query.queryItems(QUrl::FullyDecoded)) {
		const QString key = pair.first.toLower();
		if (key == QStringLiteral("server") || key == QStringLiteral("host")) {
			server = pair.second.trimmed();
		} else if (key == QStringLiteral("port")) {
			portStr = pair.second.trimmed();
		} else if (key == QStringLiteral("secret")) {
			secret = pair.second.trimmed();
		} else if (key == QStringLiteral("user") || key == QStringLiteral("username")) {
			user = pair.second;
		} else if (key == QStringLiteral("pass") || key == QStringLiteral("password")) {
			pass = pair.second;
		}
	}

	bool portOk = false;
	const int port = portStr.toInt(&portOk);
	if (server.isEmpty() || !portOk || port <= 0 || port > 65535) {
		return std::nullopt;
	}

	ProxyServerItem item;
	item.type = proxyType;
	item.host = server;
	item.port = port;
	if (proxyType == 2) {
		secret.replace(QLatin1Char('+'), QLatin1Char('-'));
		secret.replace(QLatin1Char('/'), QLatin1Char('_'));
		if (!isValidMtprotoSecret(secret)) {
			return std::nullopt;
		}
		item.passwordOrSecret = secret;
	} else {
		item.user = user;
		item.passwordOrSecret = pass;
	}
	return item;
}

ProxyConfirmDialog::ProxyConfirmDialog(const ProxyServerItem &item, QWidget *parent)
: QDialog(parent)
, _item(item) {
	setupUi();
}

void ProxyConfirmDialog::setupUi() {
	setWindowTitle(QStringLiteral("Подключение прокси — NostalgyGram"));
	setWindowIcon(Theme::icon(Theme::IconId::Preferences));
	setWindowFlags(windowFlags() | Qt::WindowStaysOnTopHint);
	setMinimumWidth(420);
	setMaximumWidth(460);
	setFont(Theme::uiFont(8, false));
	Theme::forceLightTitleBar(this);

	setStyleSheet(QStringLiteral(
		"QDialog { background: #F0F0F0; color: #000000; }"
		"QGroupBox { color: #000000; font-weight: bold; border: 1px solid #C0C0C0; margin-top: 8px; padding-top: 6px; }"
		"QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }"
		"QLabel { color: #000000; font-weight: normal; }"
	));

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(10, 10, 10, 10);
	root->setSpacing(8);

	auto *hdr = new QHBoxLayout();
	hdr->setSpacing(10);
	auto *ico = new QLabel(this);
	ico->setFixedSize(36, 36);
	ico->setAlignment(Qt::AlignCenter);
	ico->setStyleSheet(QStringLiteral("QLabel { background: #FFFFFF; border: 1px solid #A0A0A0; }"));
	ico->setPixmap(Theme::icon(Theme::IconId::Preferences).pixmap(28, 28));
	hdr->addWidget(ico);

	auto *title = new QLabel(
		QStringLiteral("<b>Подключить прокси-сервер в NostalgyGram?</b><br/>"
			"Прокси будет добавлен в список и активирован для подключения к Telegram."),
		this);
	title->setWordWrap(true);
	hdr->addWidget(title, 1);
	root->addLayout(hdr);

	auto *gb = new QGroupBox(QStringLiteral("Параметры прокси"), this);
	auto *form = new QFormLayout(gb);
	form->setSpacing(5);

	auto *lblType = new QLabel(QStringLiteral("<b>%1</b>").arg(proxyTypeDescription(_item).toHtmlEscaped()), gb);
	auto *lblServer = new QLabel(_item.host, gb);
	lblServer->setTextInteractionFlags(Qt::TextSelectableByMouse);
	auto *lblPort = new QLabel(QString::number(_item.port), gb);
	form->addRow(QStringLiteral("Тип:"), lblType);
	form->addRow(QStringLiteral("Сервер:"), lblServer);
	form->addRow(QStringLiteral("Порт:"), lblPort);

	if (_item.type == 2) {
		const QString secretShort = _item.passwordOrSecret.size() > 38
			? (_item.passwordOrSecret.left(34) + QStringLiteral("..."))
			: _item.passwordOrSecret;
		auto *lblSec = new QLabel(secretShort, gb);
		lblSec->setToolTip(_item.passwordOrSecret);
		lblSec->setTextInteractionFlags(Qt::TextSelectableByMouse);
		form->addRow(QStringLiteral("Секрет:"), lblSec);
	} else if (!_item.user.isEmpty()) {
		form->addRow(QStringLiteral("Логин:"), new QLabel(_item.user, gb));
	}
	root->addWidget(gb);

	auto *foot = new QHBoxLayout();
	foot->addStretch(1);
	auto *btnConnect = new QipActionButton(QStringLiteral("Подключить прокси"), this);
	btnConnect->setFont(Theme::uiFont(8, true));
	btnConnect->setFixedWidth(150);
	connect(btnConnect, &QPushButton::clicked, this, &QDialog::accept);
	foot->addWidget(btnConnect);

	auto *btnCancel = new QipActionButton(QStringLiteral("Отмена"), this);
	btnCancel->setFixedWidth(84);
	connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
	foot->addWidget(btnCancel);

	root->addLayout(foot);
}

} // namespace Nostalgy
