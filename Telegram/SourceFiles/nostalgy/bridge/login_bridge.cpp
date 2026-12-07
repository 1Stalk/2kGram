#include "nostalgy/bridge/login_bridge.h"

#include "base/random.h"
#include "base/unixtime.h"
#include "core/application.h"
#include "data/data_chat_filters.h"
#include "data/data_session.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "main/main_session_settings.h"
#include "mtproto/mtp_instance.h"
#include "qr/qr_generate.h"
#include "storage/storage_account.h"

#include <QtCore/QEvent>
#include <QtCore/QRegularExpression>
#include <QtGui/QPainter>

namespace Nostalgy {
namespace {

QString digitsOnly(QString value) {
	static const QRegularExpression re(QStringLiteral("[^0-9]"));
	return value.replace(re, QString());
}

QString formatAuthErrorRu(const QString &code) {
	if (code == QStringLiteral("PHONE_NUMBER_INVALID")) {
		return QStringLiteral("Неверный формат номера телефона.");
	}
	if (code == QStringLiteral("PHONE_NUMBER_BANNED")) {
		return QStringLiteral("Этот номер заблокирован в Telegram.");
	}
	if (code == QStringLiteral("PHONE_NUMBER_FLOOD")) {
		return QStringLiteral("Слишком много попыток для этого номера. Попробуйте позже.");
	}
	if (code == QStringLiteral("PHONE_CODE_INVALID") || code == QStringLiteral("PHONE_CODE_EMPTY")) {
		return QStringLiteral("Неверный код подтверждения.");
	}
	if (code == QStringLiteral("PHONE_CODE_EXPIRED")) {
		return QStringLiteral("Срок действия кода истёк. Запросите код заново.");
	}
	if (code == QStringLiteral("PASSWORD_HASH_INVALID")) {
		return QStringLiteral("Неверный облачный пароль (2FA).");
	}
	if (code.startsWith(QStringLiteral("FLOOD_WAIT_"))) {
		return QStringLiteral("Слишком много запросов (%1). Подождите немного.").arg(code);
	}
	return QStringLiteral("Ошибка Telegram: %1").arg(code);
}

QImage renderScannableQr(const QString &url) {
	const auto encoded = Qr::Encode(url, Qr::Redundancy::Quartile);
	if (encoded.size <= 0) {
		return QImage();
	}
	return Qr::Generate(encoded, 5, Qt::black, Qt::white);
}

class QuitOnCloseFilter final : public QObject {
public:
	explicit QuitOnCloseFilter(bool *ignoreFlag, QObject *parent = nullptr)
	: QObject(parent)
	, _ignoreFlag(ignoreFlag) {}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override {
		if (event->type() == QEvent::Close && _ignoreFlag && !(*_ignoreFlag)) {
			Core::Quit();
		}
		return QObject::eventFilter(watched, event);
	}

private:
	bool *_ignoreFlag = nullptr;
};

} // namespace

LoginBridge::LoginBridge(QObject *parent)
: QObject(parent)
, _qrRefreshTimer([=] { requestQrToken(); }) {
}

LoginBridge::~LoginBridge() {
	stop();
}

void LoginBridge::start(not_null<Main::Account*> account) {
	if (_account == account.get() && _window && _window->isVisible()) {
		activate();
		return;
	}

	stop();
	_account = account.get();
	_api = std::make_unique<MTP::Sender>(&_account->mtp());

	_window = std::make_unique<LoginWindow>();
	_window->setLiveAuthMode(true);
	_window->installEventFilter(new QuitOnCloseFilter(&_closingProgrammatically, _window.get()));

	connect(_window.get(), &LoginWindow::stepChanged, this, [this](LoginWindow::Step step) {
		if (step == LoginWindow::Step::QrCode) {
			_qrPaused = false;
			requestQrToken();
		} else {
			_qrPaused = true;
			_qrRefreshTimer.cancel();
			cancelActiveRequest();
		}
	});
	connect(_window.get(), &LoginWindow::phoneSubmitted, this, &LoginBridge::submitPhone);
	connect(_window.get(), &LoginWindow::codeSubmitted, this, &LoginBridge::submitCode);
	connect(_window.get(), &LoginWindow::passwordSubmitted, this, &LoginBridge::submitPassword);
	connect(_window.get(), &LoginWindow::qrRefreshRequested, this, [this] {
		_qrPaused = false;
		requestQrToken();
	});
	connect(_window.get(), &LoginWindow::proxySettingsRequested, this, &LoginBridge::proxySettingsRequested);

	_account->mtpUpdates(
	) | rpl::on_next([=](const MTPUpdates &updates) {
		checkUpdatesForLoginToken(updates);
	}, _accountLifetime);

	_account->mtp().mainDcIdValue(
	) | rpl::on_next([=] {
		if (!_qrPaused) {
			cancelActiveRequest();
			requestQrToken();
		}
	}, _accountLifetime);

	_qrPaused = false;
	_window->setStep(LoginWindow::Step::QrCode);
	_window->setStatusMessage(QStringLiteral("Подключение к серверам Telegram..."));
	_window->show();
	_window->raise();
	_window->activateWindow();
	requestQrToken();
}

void LoginBridge::stop() {
	_qrRefreshTimer.cancel();
	cancelActiveRequest();
	_accountLifetime.destroy();
	_api.reset();
	_account = nullptr;
	_phone.clear();
	_phoneCodeHash.clear();
	_pendingPasswordHash.clear();
	_retriedSrp = false;
	_forceQrRefresh = false;
	_qrPaused = true;

	if (_window) {
		_closingProgrammatically = true;
		_window->hide();
		_window.reset();
		_closingProgrammatically = false;
	}
}

bool LoginBridge::isVisible() const {
	return _window && _window->isVisible();
}

void LoginBridge::activate() {
	if (_window) {
		_window->show();
		_window->raise();
		_window->activateWindow();
	}
}

void LoginBridge::hide() {
	if (_window) {
		_closingProgrammatically = true;
		_window->hide();
		_closingProgrammatically = false;
	}
}

void LoginBridge::cancelActiveRequest() {
	if (_api && _requestId) {
		_api->request(base::take(_requestId)).cancel();
	} else {
		_requestId = 0;
	}
}

void LoginBridge::requestQrToken() {
	if (!_api || _requestId || _qrPaused) {
		return;
	}
	_requestId = _api->request(MTPauth_ExportLoginToken(
		MTP_int(ApiId),
		MTP_string(ApiHash),
		MTP_vector<MTPlong>(0)
	)).done([=](const MTPauth_LoginToken &result) {
		handleQrTokenResult(result);
	}).fail([=](const MTP::Error &error) {
		handleQrTokenError(error);
	}).send();
}

void LoginBridge::handleQrTokenResult(const MTPauth_LoginToken &result) {
	result.match([&](const MTPDauth_loginToken &data) {
		_requestId = 0;
		const QByteArray encoded = data.vtoken().v.toBase64(QByteArray::Base64UrlEncoding);
		const QString url = QStringLiteral("tg://login?token=%1").arg(QString::fromLatin1(encoded));
		if (_window) {
			const QImage qrImg = renderScannableQr(url);
			if (!qrImg.isNull()) {
				_window->setQrImage(qrImg);
			} else {
				_window->setQrPayload(url);
			}
			_window->setStatusMessage(QStringLiteral("Отсканируйте QR-код в Telegram на телефоне"));
		}
		if (base::take(_forceQrRefresh)) {
			requestQrToken();
		} else {
			const auto left = data.vexpires().v - base::unixtime::now();
			_qrRefreshTimer.callOnce(std::max(left, 2) * crl::time(1000));
		}
	}, [&](const MTPDauth_loginTokenMigrateTo &data) {
		importQrTokenToDc(data.vdc_id().v, data.vtoken().v);
	}, [&](const MTPDauth_loginTokenSuccess &data) {
		_requestId = 0;
		finishAuthorization(data.vauthorization());
	});
}

void LoginBridge::handleQrTokenError(const MTP::Error &error) {
	_requestId = 0;
	if (error.type() == QStringLiteral("SESSION_PASSWORD_NEEDED")) {
		_qrPaused = true;
		_qrRefreshTimer.cancel();
		requestPasswordState(false);
		return;
	}
	if (base::take(_forceQrRefresh)) {
		requestQrToken();
		return;
	}
	if (_window) {
		_window->setStatusMessage(formatAuthErrorRu(error.type()), true);
	}
	_qrRefreshTimer.callOnce(5000);
}

void LoginBridge::importQrTokenToDc(MTP::DcId dcId, const QByteArray &token) {
	if (!_api || !_account) return;
	_account->mtp().setMainDcId(dcId);
	_requestId = _api->request(MTPauth_ImportLoginToken(
		MTP_bytes(token)
	)).done([=](const MTPauth_LoginToken &result) {
		handleQrTokenResult(result);
	}).fail([=](const MTP::Error &error) {
		handleQrTokenError(error);
	}).toDC(dcId).send();
}

void LoginBridge::checkUpdatesForLoginToken(const MTPUpdates &updates) {
	updates.match([&](const MTPDupdateShort &data) {
		checkUpdateForLoginToken(data.vupdate());
	}, [&](const MTPDupdates &data) {
		for (const auto &u : data.vupdates().v) {
			checkUpdateForLoginToken(u);
		}
	}, [&](const MTPDupdatesCombined &data) {
		for (const auto &u : data.vupdates().v) {
			checkUpdateForLoginToken(u);
		}
	}, [](const auto &) {});
}

void LoginBridge::checkUpdateForLoginToken(const MTPUpdate &update) {
	update.match([&](const MTPDupdateLoginToken &) {
		if (_qrPaused) return;
		if (_requestId) {
			_forceQrRefresh = true;
		} else {
			_qrRefreshTimer.cancel();
			requestQrToken();
		}
	}, [](const auto &) {});
}

void LoginBridge::submitPhone(const QString &phoneRaw) {
	if (!_api || !_account) return;
	const QString clean = digitsOnly(phoneRaw);
	if (clean.size() < 5) {
		if (_window) {
			_window->setStatusMessage(QStringLiteral("Введите корректный номер телефона (например, +7 999 123-45-67)."), true);
		}
		return;
	}

	cancelActiveRequest();
	_qrPaused = true;
	_qrRefreshTimer.cancel();
	_phone = clean;
	_account->mtp().setUserPhone(phoneRaw);

	if (_window) {
		_window->setStatusMessage(QStringLiteral("Отправка кода подтверждения..."));
	}

	_requestId = _api->request(MTPauth_SendCode(
		MTP_string(phoneRaw),
		MTP_int(ApiId),
		MTP_string(ApiHash),
		MTP_codeSettings(
			MTP_flags(0),
			MTPVector<MTPbytes>(),
			MTPstring(),
			MTPBool())
	)).done([=](const MTPauth_SentCode &result) {
		_requestId = 0;
		result.match([&](const MTPDauth_sentCode &data) {
			_phoneCodeHash = qba(data.vphone_code_hash());
			QString hint = QStringLiteral("Код отправлен на %1").arg(phoneRaw);
			if (data.vtype().type() == mtpc_auth_sentCodeTypeApp) {
				hint = QStringLiteral("Код отправлен в приложение Telegram для %1").arg(phoneRaw);
			} else if (data.vtype().type() == mtpc_auth_sentCodeTypeSms) {
				hint = QStringLiteral("Код отправлен по SMS на %1").arg(phoneRaw);
			}
			if (_window) {
				_window->setCodeHint(hint);
				_window->setStep(LoginWindow::Step::Code);
			}
		}, [&](const MTPDauth_sentCodeSuccess &data) {
			finishAuthorization(data.vauthorization());
		}, [&](const MTPDauth_sentCodePaymentRequired &) {
			if (_window) {
				_window->setStatusMessage(QStringLiteral("Требуется подтверждение на мобильном устройстве."), true);
			}
		});
	}).fail([=](const MTP::Error &error) {
		_requestId = 0;
		if (_window) {
			_window->setStatusMessage(formatAuthErrorRu(error.type()), true);
		}
	}).handleFloodErrors().send();
}

void LoginBridge::submitCode(const QString &code) {
	if (!_api) return;
	cancelActiveRequest();

	if (_window) {
		_window->setStatusMessage(QStringLiteral("Проверка кода..."));
	}

	_requestId = _api->request(MTPauth_SignIn(
		MTP_flags(MTPauth_SignIn::Flag::f_phone_code),
		MTP_string(_phone),
		MTP_bytes(_phoneCodeHash),
		MTP_string(code),
		MTP_emailVerificationCode(MTPstring())
	)).done([=](const MTPauth_Authorization &result) {
		_requestId = 0;
		finishAuthorization(result);
	}).fail([=](const MTP::Error &error) {
		_requestId = 0;
		if (error.type() == QStringLiteral("SESSION_PASSWORD_NEEDED")) {
			requestPasswordState(false);
		} else if (_window) {
			_window->setStatusMessage(formatAuthErrorRu(error.type()), true);
		}
	}).handleFloodErrors().send();
}

void LoginBridge::requestPasswordState(bool autoSubmitPendingHash) {
	if (!_api) return;
	cancelActiveRequest();

	if (_window) {
		_window->setStatusMessage(QStringLiteral("Запрос параметров облачного пароля (2FA)..."));
	}

	_requestId = _api->request(MTPaccount_GetPassword(
	)).done([=](const MTPaccount_Password &result) {
		_requestId = 0;
		result.match([&](const MTPDaccount_password &data) {
			base::RandomAddSeed(bytes::make_span(data.vsecure_random().v));
			_pwdState = Core::ParseCloudPasswordState(data);
			if (autoSubmitPendingHash && !_pendingPasswordHash.empty()) {
				sendPasswordCheck();
			} else if (_window) {
				_window->setPasswordHint(_pwdState.hint);
				_window->setStep(LoginWindow::Step::Password2FA);
			}
		});
	}).fail([=](const MTP::Error &error) {
		_requestId = 0;
		if (_window) {
			_window->setStatusMessage(formatAuthErrorRu(error.type()), true);
		}
	}).send();
}

void LoginBridge::submitPassword(const QString &password) {
	if (!_api) return;
	if (!_pwdState.mtp.request) {
		requestPasswordState(false);
		return;
	}
	_retriedSrp = false;
	const QByteArray utf8 = password.toUtf8();
	_pendingPasswordHash = Core::ComputeCloudPasswordHash(
		_pwdState.mtp.request.algo,
		bytes::make_span(utf8));
	sendPasswordCheck();
}

void LoginBridge::sendPasswordCheck() {
	if (!_api) return;
	const auto check = Core::ComputeCloudPasswordCheck(
		_pwdState.mtp.request,
		_pendingPasswordHash);
	if (!check) {
		if (_window) {
			_window->setStatusMessage(QStringLiteral("Не удалось вычислить SRP-хэш пароля."), true);
		}
		return;
	}
	_pwdState.mtp.request.id = 0;
	if (_window) {
		_window->setStatusMessage(QStringLiteral("Проверка облачного пароля..."));
	}

	_requestId = _api->request(
		MTPauth_CheckPassword(check.result)
	).done([=](const MTPauth_Authorization &result) {
		_requestId = 0;
		finishAuthorization(result);
	}).fail([=](const MTP::Error &error) {
		_requestId = 0;
		if (error.type() == QStringLiteral("SRP_ID_INVALID") && !_retriedSrp) {
			_retriedSrp = true;
			requestPasswordState(true);
			return;
		}
		if (_window) {
			_window->setStatusMessage(formatAuthErrorRu(error.type()), true);
		}
	}).handleFloodErrors().send();
}

void LoginBridge::finishAuthorization(const MTPauth_Authorization &auth) {
	auth.match([&](const MTPDauth_authorization &data) {
		if (data.vuser().type() != mtpc_user || !data.vuser().c_user().is_self()) {
			if (_window) {
				_window->setStatusMessage(QStringLiteral("Некорректный ответ авторизации Telegram."), true);
			}
			return;
		}
		createSessionFromUser(data.vuser());
	}, [&](const MTPDauth_authorizationSignUpRequired &) {
		if (_window) {
			_window->setStatusMessage(
				QStringLiteral("Регистрация нового аккаунта доступна через мобильный Telegram."),
				true);
		}
	});
}

void LoginBridge::createSessionFromUser(const MTPUser &user) {
	if (!_api || !_account) return;
	if (_window) {
		_window->setStatusMessage(QStringLiteral("Вход выполнен! Загрузка чатов..."));
	}

	const auto account = _account;
	const auto finishWithFilters = [=](const QVector<MTPDialogFilter> &filters, bool tagsEnabled) {
		auto settings = std::make_unique<Main::SessionSettings>();
		const auto hasFilters = ranges::contains(
			filters,
			mtpc_dialogFilter,
			&MTPDialogFilter::type);
		settings->setDialogsFiltersEnabled(hasFilters);

		account->createSession(user, std::move(settings));
		account->local().enforceModernStorageIdBots();
		account->local().writeMtpData();

		auto &session = account->session();
		session.data().chatsFilters().setPreloaded(filters, tagsEnabled);
		if (hasFilters) {
			session.saveSettingsDelayed();
		}
	};

	_requestId = _api->request(MTPmessages_GetDialogFilters(
	)).done([=](const MTPmessages_DialogFilters &result) {
		_requestId = 0;
		const auto &d = result.data();
		finishWithFilters(d.vfilters().v, d.is_tags_enabled());
	}).fail([=] {
		_requestId = 0;
		finishWithFilters(QVector<MTPDialogFilter>(), false);
	}).send();
}

} // namespace Nostalgy
