#include "nostalgy/packs/update_manager.h"

#include "nostalgy/packs/pack_manager.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QProcess>
#include <QtCore/QRegularExpression>
#include <QtCore/QStandardPaths>
#include <QtCore/QUrl>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

namespace Nostalgy {
namespace {

QString escapePsSingleQuoted(QString s) {
	return s.replace(QLatin1Char('\''), QStringLiteral("''"));
}

int scoreWindowsZipAsset(const QString &fileName) {
	const QString lower = fileName.toLower();
	if (!lower.endsWith(QStringLiteral(".zip"))) {
		return -1;
	}
	if (lower.contains(QStringLiteral("pdb"))
		|| lower.contains(QStringLiteral("symbols"))
		|| lower.contains(QStringLiteral("source"))
		|| lower.contains(QStringLiteral("src"))) {
		return -1;
	}
	int score = 10;
	if (lower.contains(QStringLiteral("win64")) || lower.contains(QStringLiteral("win-x64"))) {
		score += 100;
	} else if (lower.contains(QStringLiteral("windows")) || lower.contains(QStringLiteral("win"))) {
		score += 60;
	}
	if (lower.contains(QStringLiteral("x64")) || lower.contains(QStringLiteral("amd64"))) {
		score += 30;
	}
	if (lower.contains(QStringLiteral("portable"))) {
		score += 10;
	}
	if (lower.contains(QStringLiteral("linux")) || lower.contains(QStringLiteral("mac")) || lower.contains(QStringLiteral("osx"))) {
		return -1;
	}
	return score;
}

QString extractObjectSha256Digest(const QJsonObject &assetObj) {
	const QString digest = assetObj.value(QStringLiteral("digest")).toString().trimmed();
	if (digest.startsWith(QStringLiteral("sha256:"), Qt::CaseInsensitive)) {
		const QString hex = digest.mid(7).trimmed().toLower();
		static const QRegularExpression hexRe(QStringLiteral("^[0-9a-f]{64}$"));
		if (hexRe.match(hex).hasMatch()) {
			return hex;
		}
	}
	return QString();
}

} // namespace

UpdateManager::UpdateManager(const QString &workRootDir, QObject *parent)
: QObject(parent)
, _currentVersion(QString::fromLatin1(kAppVersion)) {
	setWorkRootDir(workRootDir);
}

UpdateManager::~UpdateManager() {
	abortActiveReply();
}

void UpdateManager::setWorkRootDir(const QString &dir) {
	if (!dir.isEmpty()) {
		_workRootDir = QDir::cleanPath(dir);
		return;
	}
	const QString base = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
	_workRootDir = base.isEmpty()
		? QDir::cleanPath(QDir::tempPath() + QStringLiteral("/NostalgyGramUpdates"))
		: QDir::cleanPath(base + QStringLiteral("/nostalgy_updates"));
}

void UpdateManager::setFeedUrl(const QString &url) {
	_feedUrl = url.trimmed();
}

QString UpdateManager::feedUrl() const {
	if (!_feedUrl.isEmpty()) {
		return _feedUrl;
	}
	const QString env = QString::fromUtf8(qgetenv("NOSTALGY_UPDATE_URL")).trimmed();
	if (!env.isEmpty()) {
		return env;
	}
	return QString::fromLatin1(kDefaultUpdateFeedUrl);
}

void UpdateManager::setCurrentVersion(const QString &ver) {
	if (!ver.trimmed().isEmpty()) {
		_currentVersion = ver.trimmed();
	}
}

bool UpdateManager::isBusy() const {
	return _state == State::Checking
		|| _state == State::Downloading
		|| _state == State::Verifying;
}

void UpdateManager::setState(State next, const QString &msg) {
	_state = next;
	_statusMessage = msg;
	Q_EMIT stateChanged(_state, _statusMessage);
}

void UpdateManager::ensureNetwork() {
	if (!_nam) {
		_nam = new QNetworkAccessManager(this);
	}
}

void UpdateManager::abortActiveReply() {
	if (_activeReply) {
		_activeReply->disconnect(this);
		_activeReply->abort();
		_activeReply->deleteLater();
		_activeReply = nullptr;
	}
	if (_downloadFile) {
		if (_downloadFile->isOpen()) {
			_downloadFile->close();
		}
		_downloadFile->deleteLater();
		_downloadFile = nullptr;
	}
}

void UpdateManager::checkForUpdates(bool manual) {
	if (isBusy()) {
		return;
	}
	_lastManualCheck = manual;
	ensureNetwork();
	abortActiveReply();

	const QUrl url(feedUrl());
	if (!url.isValid()) {
		setState(State::Error, QStringLiteral("Некорректный URL обновлений."));
		return;
	}

	setState(State::Checking, QStringLiteral("Проверка обновлений NostalgyGram на GitHub..."));

	QNetworkRequest req(url);
	req.setHeader(
		QNetworkRequest::UserAgentHeader,
		QStringLiteral("NostalgyGramDesktop/%1").arg(_currentVersion));
	req.setRawHeader("Accept", "application/vnd.github+json");
	req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

	QNetworkReply *reply = _nam->get(req);
	_activeReply = reply;
	connect(reply, &QNetworkReply::finished, this, [this, reply, manual] {
		handleCheckReply(reply, manual);
	});
}

void UpdateManager::handleCheckReply(QNetworkReply *reply, bool manual) {
	if (_activeReply == reply) {
		_activeReply = nullptr;
	}
	const int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
	const QByteArray payload = reply->readAll();
	const QString errStr = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
	reply->deleteLater();

	if (statusCode == 404) {
		_release = UpdateReleaseInfo{};
		setState(
			State::UpToDate,
			manual
				? QStringLiteral("Релизы на GitHub пока не опубликованы (текущая версия v%1).").arg(_currentVersion)
				: QStringLiteral("Установлена актуальная версия v%1.").arg(_currentVersion));
		return;
	}
	if (!errStr.isEmpty() || payload.isEmpty()) {
		setState(
			State::Error,
			QStringLiteral("Не удалось проверить обновления: %1").arg(
				errStr.isEmpty() ? QStringLiteral("пустой ответ сервера") : errStr));
		return;
	}

	QString parseErr;
	const auto parsed = parseReleaseJson(payload, &parseErr);
	if (!parsed.has_value()) {
		setState(State::Error, parseErr.isEmpty() ? QStringLiteral("Некорректный JSON ответа GitHub.") : parseErr);
		return;
	}

	_release = *parsed;
	if (!isVersionNewer(_release.version, _currentVersion)) {
		setState(
			State::UpToDate,
			QStringLiteral("У вас установлена последняя версия (v%1).").arg(_currentVersion));
		return;
	}

	setState(
		State::UpdateAvailable,
		QStringLiteral("Доступна новая версия NostalgyGram v%1").arg(_release.version));
	Q_EMIT updateAvailable(_release, manual);
}

void UpdateManager::downloadAndPrepareUpdate() {
	if (isBusy()) {
		return;
	}
	if (_release.assetDownloadUrl.isEmpty()) {
		setState(State::Error, QStringLiteral("В релизе не найден ZIP-архив для Windows x64."));
		return;
	}

	ensureNetwork();
	abortActiveReply();

	QDir().mkpath(_workRootDir);
	const QString safeName = QFileInfo(_release.assetName).fileName().isEmpty()
		? QStringLiteral("nostalgy_update.zip")
		: QFileInfo(_release.assetName).fileName();
	_downloadFilePath = QDir(_workRootDir).filePath(safeName);
	QFile::remove(_downloadFilePath);

	_downloadFile = new QFile(_downloadFilePath, this);
	if (!_downloadFile->open(QIODevice::WriteOnly)) {
		const QString err = _downloadFile->errorString();
		_downloadFile->deleteLater();
		_downloadFile = nullptr;
		setState(State::Error, QStringLiteral("Не удалось создать временный файл обновления: %1").arg(err));
		return;
	}

	setState(State::Downloading, QStringLiteral("Загрузка %1...").arg(safeName));

	QNetworkRequest req(QUrl(_release.assetDownloadUrl));
	req.setHeader(
		QNetworkRequest::UserAgentHeader,
		QStringLiteral("NostalgyGramDesktop/%1").arg(_currentVersion));
	req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);

	QNetworkReply *reply = _nam->get(req);
	_activeReply = reply;
	connect(reply, &QNetworkReply::readyRead, this, &UpdateManager::handleDownloadReadyRead);
	connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 rec, qint64 tot) {
		const qint64 effectiveTotal = tot > 0 ? tot : _release.assetSize;
		Q_EMIT downloadProgress(rec, effectiveTotal);
	});
	connect(reply, &QNetworkReply::finished, this, [this, reply] {
		handleDownloadFinished(reply);
	});
}

void UpdateManager::cancelDownload() {
	if (_state != State::Downloading) {
		return;
	}
	abortActiveReply();
	if (!_downloadFilePath.isEmpty()) {
		QFile::remove(_downloadFilePath);
	}
	setState(State::UpdateAvailable, QStringLiteral("Загрузка отменена."));
}

void UpdateManager::handleDownloadReadyRead() {
	if (!_activeReply || !_downloadFile) {
		return;
	}
	const QByteArray chunk = _activeReply->readAll();
	if (!chunk.isEmpty()) {
		_downloadFile->write(chunk);
	}
}

void UpdateManager::handleDownloadFinished(QNetworkReply *reply) {
	if (_activeReply == reply) {
		_activeReply = nullptr;
	}
	if (_downloadFile) {
		const QByteArray tail = reply->readAll();
		if (!tail.isEmpty()) {
			_downloadFile->write(tail);
		}
		_downloadFile->flush();
		_downloadFile->close();
		_downloadFile->deleteLater();
		_downloadFile = nullptr;
	}

	const QString errStr = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
	reply->deleteLater();

	if (!errStr.isEmpty()) {
		QFile::remove(_downloadFilePath);
		setState(State::Error, QStringLiteral("Ошибка загрузки обновления: %1").arg(errStr));
		return;
	}

	QString verifyErr;
	if (!verifyAndExtractArchive(_downloadFilePath, &verifyErr)) {
		setState(State::Error, verifyErr);
		return;
	}

	setState(
		State::ReadyToInstall,
		QStringLiteral("Обновление v%1 готово к установке и перезапуску.").arg(_release.version));
	Q_EMIT readyToInstall(_release);
}

bool UpdateManager::verifyAndExtractArchive(const QString &zipPath, QString *errorOut) {
	setState(State::Verifying, QStringLiteral("Проверка целостности и распаковка..."));

	if (!_release.expectedSha256.isEmpty()) {
		const QString actualSha = computeFileSha256(zipPath);
		if (actualSha.compare(_release.expectedSha256, Qt::CaseInsensitive) != 0) {
			QFile::remove(zipPath);
			if (errorOut) {
				*errorOut = QStringLiteral("Ошибка проверки SHA-256! Ожидалось: %1, получено: %2")
					.arg(_release.expectedSha256.left(16), actualSha.left(16));
			}
			return false;
		}
		_release.sha256Verified = true;
	} else {
		_release.sha256Verified = false;
	}

	const QString extractDir = QDir(_workRootDir).filePath(QStringLiteral("extracted"));
	QDir(extractDir).removeRecursively();
	QDir().mkpath(extractDir);

	QString extractErr;
	constexpr qint64 kMaxUpdateEntryBytes = 512LL * 1024 * 1024;
	if (!PackManager::extractZipFile(zipPath, extractDir, &extractErr, kMaxUpdateEntryBytes)) {
		if (errorOut) {
			*errorOut = extractErr.isEmpty() ? QStringLiteral("Не удалось распаковать архив обновления.") : extractErr;
		}
		return false;
	}

	const QString payloadRoot = findPayloadRootDir(extractDir);
	if (payloadRoot.isEmpty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("В архиве не найден исполняемый файл %1.")
				.arg(QString::fromLatin1(kAppExecutableName));
		}
		return false;
	}

	_release.payloadDir = payloadRoot;
	return true;
}

bool UpdateManager::installAndRestart(bool dryRun, const QString &targetAppDirOverride) {
	if (_state != State::ReadyToInstall || _release.payloadDir.isEmpty()) {
		return false;
	}
	const QString targetAppDir = targetAppDirOverride.isEmpty()
		? QCoreApplication::applicationDirPath()
		: QDir::cleanPath(targetAppDirOverride);

	QStringList restartArgs;
	const QStringList argv = QCoreApplication::arguments();
	for (int i = 1; i < argv.size(); ++i) {
		const QString arg = argv.at(i);
		if (arg == QStringLiteral("-workdir") && i + 1 < argv.size()) {
			restartArgs << arg << argv.at(i + 1);
			++i;
		} else if (arg == QStringLiteral("-debug")) {
			restartArgs << arg;
		}
	}

	const QString scriptText = buildPowerShellUpdaterScript(
		QCoreApplication::applicationPid(),
		_release.payloadDir,
		targetAppDir,
		_workRootDir,
		QString::fromLatin1(kAppExecutableName),
		restartArgs);

	QDir().mkpath(_workRootDir);
	const QString scriptPath = QDir(_workRootDir).filePath(QStringLiteral("apply_update.ps1"));
	QFile f(scriptPath);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
		setState(State::Error, QStringLiteral("Не удалось записать скрипт обновления: %1").arg(f.errorString()));
		return false;
	}
	// UTF-8 BOM ensures PowerShell 5.1 reads Cyrillic/Unicode paths properly.
	f.write("\xEF\xBB\xBF");
	f.write(scriptText.toUtf8());
	f.close();

	_release.updaterScriptPath = scriptPath;
	if (dryRun) {
		return true;
	}

#ifdef Q_OS_WIN
	const bool launched = QProcess::startDetached(
		QStringLiteral("powershell.exe"),
		{
			QStringLiteral("-NoProfile"),
			QStringLiteral("-ExecutionPolicy"),
			QStringLiteral("Bypass"),
			QStringLiteral("-WindowStyle"),
			QStringLiteral("Hidden"),
			QStringLiteral("-File"),
			QDir::toNativeSeparators(scriptPath),
		});
	if (!launched) {
		setState(State::Error, QStringLiteral("Не удалось запустить процесс установки обновления."));
		return false;
	}
	Q_EMIT restartRequested();
	return true;
#else
	setState(State::Error, QStringLiteral("Автоустановка обновлений поддерживается только на Windows."));
	return false;
#endif
}

UpdateManager::SemVer UpdateManager::parseSemVer(const QString &versionStr) {
	SemVer out;
	QString s = versionStr.trimmed();
	if (s.startsWith(QLatin1Char('v'), Qt::CaseInsensitive)) {
		s = s.mid(1).trimmed();
	}
	static const QRegularExpression re(
		QStringLiteral("^(\\d+)(?:\\.(\\d+))?(?:\\.(\\d+))?(?:-([0-9A-Za-z.\\-]+))?(?:\\+.*)?$"));
	const auto m = re.match(s);
	if (!m.hasMatch()) {
		return out;
	}
	out.major = m.captured(1).toInt();
	out.minor = m.captured(2).isEmpty() ? 0 : m.captured(2).toInt();
	out.patch = m.captured(3).isEmpty() ? 0 : m.captured(3).toInt();
	out.preRelease = m.captured(4);
	out.valid = true;
	return out;
}

int UpdateManager::compareSemVer(const SemVer &a, const SemVer &b) {
	if (a.major != b.major) return (a.major < b.major) ? -1 : 1;
	if (a.minor != b.minor) return (a.minor < b.minor) ? -1 : 1;
	if (a.patch != b.patch) return (a.patch < b.patch) ? -1 : 1;
	if (a.preRelease == b.preRelease) return 0;
	if (a.preRelease.isEmpty()) return 1;  // stable > pre-release
	if (b.preRelease.isEmpty()) return -1;
	return QString::compare(a.preRelease, b.preRelease, Qt::CaseInsensitive);
}

bool UpdateManager::isVersionNewer(const QString &remoteTag, const QString &localVersion) {
	const SemVer r = parseSemVer(remoteTag);
	const SemVer l = parseSemVer(localVersion);
	if (!r.valid || !l.valid) {
		return false;
	}
	return compareSemVer(r, l) > 0;
}

QString UpdateManager::extractSha256FromText(const QString &text, const QString &assetName) {
	if (text.isEmpty()) {
		return QString();
	}
	// Prefer a SHA-256 line mentioning the specific asset file name if present.
	if (!assetName.isEmpty()) {
		const QString escaped = QRegularExpression::escape(assetName);
		const QRegularExpression assetRe(
			QStringLiteral("(?:([0-9a-fA-F]{64})\\s+\\*?%1|%1[^\\r\\n]{0,40}?([0-9a-fA-F]{64}))").arg(escaped));
		const auto m = assetRe.match(text);
		if (m.hasMatch()) {
			const QString hit = !m.captured(1).isEmpty() ? m.captured(1) : m.captured(2);
			return hit.toLower();
		}
	}
	// Fallback: "SHA256: <64hex>" or "sha-256: <64hex>"
	static const QRegularExpression labelRe(QStringLiteral("sha-?256\\s*[:=]\\s*`?([0-9a-fA-F]{64})`?"), QRegularExpression::CaseInsensitiveOption);
	const auto lm = labelRe.match(text);
	if (lm.hasMatch()) {
		return lm.captured(1).toLower();
	}
	return QString();
}

std::optional<UpdateReleaseInfo> UpdateManager::parseReleaseJson(const QByteArray &jsonBytes, QString *errorOut) {
	QJsonParseError jerr;
	const QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &jerr);
	if (jerr.error != QJsonParseError::NoError) {
		if (errorOut) {
			*errorOut = QStringLiteral("Ошибка разбора JSON: %1").arg(jerr.errorString());
		}
		return std::nullopt;
	}

	QJsonObject relObj;
	if (doc.isObject()) {
		relObj = doc.object();
	} else if (doc.isArray()) {
		const QJsonArray arr = doc.array();
		for (const QJsonValue &v : arr) {
			const QJsonObject o = v.toObject();
			if (!o.value(QStringLiteral("draft")).toBool() && !o.value(QStringLiteral("prerelease")).toBool()) {
				relObj = o;
				break;
			}
		}
		if (relObj.isEmpty() && !arr.isEmpty()) {
			relObj = arr.first().toObject();
		}
	}

	if (relObj.isEmpty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Список релизов пуст.");
		}
		return std::nullopt;
	}

	UpdateReleaseInfo info;
	info.tagName = relObj.value(QStringLiteral("tag_name")).toString().trimmed();
	if (info.tagName.isEmpty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("В ответе GitHub отсутствует tag_name.");
		}
		return std::nullopt;
	}
	const SemVer sv = parseSemVer(info.tagName);
	if (!sv.valid) {
		if (errorOut) {
			*errorOut = QStringLiteral("Неподдерживаемый формат версии тега: %1").arg(info.tagName);
		}
		return std::nullopt;
	}
	info.version = QStringLiteral("%1.%2.%3").arg(sv.major).arg(sv.minor).arg(sv.patch);
	if (!sv.preRelease.isEmpty()) {
		info.version += QLatin1Char('-') + sv.preRelease;
	}

	info.title = relObj.value(QStringLiteral("name")).toString().trimmed();
	if (info.title.isEmpty()) {
		info.title = info.tagName;
	}
	info.changelog = relObj.value(QStringLiteral("body")).toString().trimmed();
	info.htmlUrl = relObj.value(QStringLiteral("html_url")).toString().trimmed();
	info.publishedAt = relObj.value(QStringLiteral("published_at")).toString().trimmed();

	const QJsonArray assets = relObj.value(QStringLiteral("assets")).toArray();
	int bestScore = -1;
	QJsonObject bestAsset;
	for (const QJsonValue &val : assets) {
		const QJsonObject asset = val.toObject();
		const QString name = asset.value(QStringLiteral("name")).toString();
		const int score = scoreWindowsZipAsset(name);
		if (score > bestScore) {
			bestScore = score;
			bestAsset = asset;
		}
	}

	if (!bestAsset.isEmpty()) {
		info.assetName = bestAsset.value(QStringLiteral("name")).toString();
		info.assetDownloadUrl = bestAsset.value(QStringLiteral("browser_download_url")).toString();
		info.assetSize = static_cast<qint64>(bestAsset.value(QStringLiteral("size")).toDouble(0.0));
		info.expectedSha256 = extractObjectSha256Digest(bestAsset);
	}
	if (info.expectedSha256.isEmpty()) {
		info.expectedSha256 = extractSha256FromText(info.changelog, info.assetName);
	}

	return info;
}

QString UpdateManager::computeFileSha256(const QString &filePath) {
	QFile f(filePath);
	if (!f.open(QIODevice::ReadOnly)) {
		return QString();
	}
	QCryptographicHash hash(QCryptographicHash::Sha256);
	QByteArray buf;
	buf.resize(65536);
	while (!f.atEnd()) {
		const qint64 n = f.read(buf.data(), buf.size());
		if (n > 0) {
			hash.addData(QByteArrayView(buf.constData(), static_cast<qsizetype>(n)));
		} else {
			break;
		}
	}
	return QString::fromLatin1(hash.result().toHex());
}

QString UpdateManager::findPayloadRootDir(const QString &extractDir) {
	const QString exeName = QString::fromLatin1(kAppExecutableName);
	if (QFileInfo::exists(QDir(extractDir).filePath(exeName))) {
		return QDir::cleanPath(extractDir);
	}
	QDir d(extractDir);
	const auto subdirs = d.entryInfoList(QDir::NoDotAndDotDot | QDir::Dirs);
	for (const QFileInfo &sub : subdirs) {
		if (QFileInfo::exists(QDir(sub.absoluteFilePath()).filePath(exeName))) {
			return QDir::cleanPath(sub.absoluteFilePath());
		}
	}
	return QString();
}

QString UpdateManager::buildPowerShellUpdaterScript(
		qint64 waitPid,
		const QString &payloadDir,
		const QString &targetAppDir,
		const QString &workRootToClean,
		const QString &exeName,
		const QStringList &restartArgs) {
	QString argsPs;
	if (!restartArgs.isEmpty()) {
		QStringList quoted;
		for (const QString &a : restartArgs) {
			quoted << QStringLiteral("'%1'").arg(escapePsSingleQuoted(a));
		}
		argsPs = quoted.join(QStringLiteral(", "));
	}

	QString s;
	s += QStringLiteral("$ErrorActionPreference = 'Stop'\n");
	s += QStringLiteral("$waitPid = %1\n").arg(waitPid);
	s += QStringLiteral("$payloadDir = '%1'\n").arg(escapePsSingleQuoted(QDir::toNativeSeparators(payloadDir)));
	s += QStringLiteral("$targetDir = '%1'\n").arg(escapePsSingleQuoted(QDir::toNativeSeparators(targetAppDir)));
	s += QStringLiteral("$cleanDir = '%1'\n").arg(escapePsSingleQuoted(QDir::toNativeSeparators(workRootToClean)));
	s += QStringLiteral("$exePath = Join-Path $targetDir '%1'\n\n").arg(escapePsSingleQuoted(exeName));
	s += QStringLiteral("try {\n");
	s += QStringLiteral("    Wait-Process -Id $waitPid -Timeout 25 -ErrorAction SilentlyContinue\n");
	s += QStringLiteral("} catch {}\n");
	s += QStringLiteral("Start-Sleep -Milliseconds 400\n\n");
	s += QStringLiteral("$copied = $false\n");
	s += QStringLiteral("for ($i = 0; $i -lt 5; $i++) {\n");
	s += QStringLiteral("    try {\n");
	s += QStringLiteral("        Copy-Item -Path (Join-Path $payloadDir '*') -Destination $targetDir -Recurse -Force\n");
	s += QStringLiteral("        $copied = $true\n");
	s += QStringLiteral("        break\n");
	s += QStringLiteral("    } catch [System.UnauthorizedAccessException] {\n");
	s += QStringLiteral("        $cmd = \"Copy-Item -Path '\" + (Join-Path $payloadDir '*') + \"' -Destination '\" + $targetDir + \"' -Recurse -Force\"\n");
	s += QStringLiteral("        $p = Start-Process -FilePath 'powershell.exe' -ArgumentList @('-NoProfile','-ExecutionPolicy','Bypass','-WindowStyle','Hidden','-Command',$cmd) -Verb RunAs -Wait -PassThru\n");
	s += QStringLiteral("        if ($p.ExitCode -eq 0) { $copied = $true; break }\n");
	s += QStringLiteral("    } catch {\n");
	s += QStringLiteral("        Start-Sleep -Milliseconds 500\n");
	s += QStringLiteral("    }\n");
	s += QStringLiteral("}\n\n");
	s += QStringLiteral("if ($copied -and (Test-Path $exePath)) {\n");
	s += QStringLiteral("    try { Remove-Item -Path $cleanDir -Recurse -Force -ErrorAction SilentlyContinue } catch {}\n");
	if (argsPs.isEmpty()) {
		s += QStringLiteral("    Start-Process -FilePath $exePath -WorkingDirectory $targetDir\n");
	} else {
		s += QStringLiteral("    $argList = @(%1)\n").arg(argsPs);
		s += QStringLiteral("    Start-Process -FilePath $exePath -ArgumentList $argList -WorkingDirectory $targetDir\n");
	}
	s += QStringLiteral("}\n");
	return s;
}

} // namespace Nostalgy
