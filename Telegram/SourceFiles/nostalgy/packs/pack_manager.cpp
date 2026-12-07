#include "nostalgy/packs/pack_manager.h"

#ifndef NOSTALGY_SANDBOX_BUILD
#include "base/zlib_help.h"
#endif

#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QProcess>
#include <QtCore/QUrl>
#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QNetworkRequest>

namespace Nostalgy {
namespace {

const QStringList kSmileyExts = {
	QStringLiteral("gif"),
	QStringLiteral("png"),
};

const QStringList kSoundExts = {
	QStringLiteral("wav"),
	QStringLiteral("mp3"),
	QStringLiteral("ogg"),
};

int countMatchingFiles(const QString &dir, const QStringList &exts) {
	if (dir.isEmpty() || !QDir(dir).exists()) {
		return 0;
	}
	int count = 0;
	QDirIterator it(dir, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		it.next();
		if (exts.contains(it.fileInfo().suffix().toLower())) {
			++count;
		}
	}
	return count;
}

bool copyDirRecursive(const QString &src, const QString &dst) {
	QDir srcDir(src);
	if (!srcDir.exists()) return false;
	if (!QDir().mkpath(dst)) return false;
	for (const QFileInfo &fi : srcDir.entryInfoList(QDir::NoDotAndDotDot | QDir::AllEntries)) {
		const QString dstPath = QDir(dst).filePath(fi.fileName());
		if (fi.isDir()) {
			if (!copyDirRecursive(fi.absoluteFilePath(), dstPath)) {
				return false;
			}
		} else {
			QFile::remove(dstPath);
			if (!QFile::copy(fi.absoluteFilePath(), dstPath)) {
				return false;
			}
		}
	}
	return true;
}

} // namespace

PackManager::PackManager(QString packsRootDir, QObject *parent)
: QObject(parent)
, _packsRootDir(QDir::cleanPath(std::move(packsRootDir)))
, _nam(new QNetworkAccessManager(this)) {
}

PackManager::~PackManager() = default;

void PackManager::setPacksRootDir(const QString &dir) {
	_packsRootDir = QDir::cleanPath(dir);
}

QString PackManager::smiliesDir() const {
	if (_packsRootDir.isEmpty()) return QString();
	return QDir(_packsRootDir).filePath(QStringLiteral("smilies"));
}

QString PackManager::soundsDir() const {
	if (_packsRootDir.isEmpty()) return QString();
	return QDir(_packsRootDir).filePath(QStringLiteral("sounds"));
}

PackStatus PackManager::status() const {
	PackStatus st;
	st.smiliesCount = countMatchingFiles(smiliesDir(), kSmileyExts);
	st.smiliesInstalled = (st.smiliesCount > 0);
	if (st.smiliesInstalled) {
		st.smiliesName = QFile::exists(QDir(smiliesDir()).filePath(QStringLiteral("_define.ini")))
			? QStringLiteral("QIP Kolobok (%1 шт.)").arg(st.smiliesCount)
			: QStringLiteral("Пак смайлов (%1 шт.)").arg(st.smiliesCount);
	}
	st.soundsCount = countMatchingFiles(soundsDir(), kSoundExts);
	st.soundsInstalled = (st.soundsCount > 0);
	if (st.soundsInstalled) {
		st.soundsName = QStringLiteral("Звуки QIP 2010 (%1 файлов)").arg(st.soundsCount);
	}
	return st;
}

void PackManager::downloadAndInstallDefaults(const QString &smiliesUrl, const QString &soundsUrl) {
	if (_busy) return;
	_busy = true;
	_pendingSmiliesUrl = smiliesUrl.trimmed();
	_pendingSoundsUrl = soundsUrl.trimmed();
	_smiliesInstalledInBatch = 0;
	_soundsInstalledInBatch = 0;
	_step = StepKind::DownloadingSmilies;
	Q_EMIT progressChanged(2, QStringLiteral("Подготовка к загрузке паков..."));
	startNextStep();
}

void PackManager::startNextStep() {
	if (_step == StepKind::DownloadingSmilies) {
		if (_pendingSmiliesUrl.isEmpty()) {
			_step = StepKind::DownloadingSounds;
			startNextStep();
			return;
		}
		startDownload(_pendingSmiliesUrl, QStringLiteral("Скачивание смайлов Kolobok..."));
		return;
	}
	if (_step == StepKind::DownloadingSounds) {
		if (_pendingSoundsUrl.isEmpty()) {
			_busy = false;
			_step = StepKind::None;
			Q_EMIT progressChanged(100, QStringLiteral("Готово!"));
			Q_EMIT packsChanged();
			Q_EMIT finished(true, QStringLiteral("Установлено смайлов: %1, звуков: %2")
				.arg(_smiliesInstalledInBatch)
				.arg(_soundsInstalledInBatch));
			return;
		}
		startDownload(_pendingSoundsUrl, QStringLiteral("Скачивание звуков QIP 2010..."));
		return;
	}
}

void PackManager::startDownload(const QString &urlStr, const QString &stageLabel) {
	const QUrl url = QUrl::fromUserInput(urlStr);
	if (!url.isValid()) {
		_busy = false;
		_step = StepKind::None;
		Q_EMIT finished(false, QStringLiteral("Некорректный URL: %1").arg(urlStr));
		return;
	}

	QNetworkRequest req(url);
	req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("NostalgyGramDesktop/1.0"));
	req.setTransferTimeout(45000);

	QNetworkReply *reply = _nam->get(req);
	const int basePct = (_step == StepKind::DownloadingSmilies) ? 0 : 50;
	Q_EMIT progressChanged(basePct + 2, stageLabel);

	connect(reply, &QNetworkReply::downloadProgress, this, [this, basePct, stageLabel](qint64 rec, qint64 tot) {
		if (tot > 0) {
			const int stepPct = qBound(0, static_cast<int>((rec * 45) / tot), 45);
			Q_EMIT progressChanged(basePct + stepPct, QStringLiteral("%1 (%2 КБ)").arg(stageLabel).arg(rec / 1024));
		}
	});

	connect(reply, &QNetworkReply::finished, this, [this, reply] {
		reply->deleteLater();
		const QByteArray bytes = reply->readAll();
		const QString err = (reply->error() != QNetworkReply::NoError) ? reply->errorString() : QString();
		handleDownloadFinished(reply, bytes, err);
	});
}

void PackManager::handleDownloadFinished(QNetworkReply *reply, const QByteArray &data, const QString &errStr) {
	Q_UNUSED(reply);
	if (!errStr.isEmpty() || data.isEmpty()) {
		_busy = false;
		const QString failedName = (_step == StepKind::DownloadingSmilies)
			? QStringLiteral("смайлов")
			: QStringLiteral("звуков");
		_step = StepKind::None;
		Q_EMIT finished(false, QStringLiteral("Ошибка скачивания %1: %2")
			.arg(failedName, errStr.isEmpty() ? QStringLiteral("пустой ответ сервера") : errStr));
		return;
	}

	const bool expectSmilies = (_step == StepKind::DownloadingSmilies);
	const bool expectSounds = (_step == StepKind::DownloadingSounds);
	QString err;
	Q_EMIT progressChanged(expectSmilies ? 46 : 95,
		expectSmilies ? QStringLiteral("Распаковка смайлов...") : QStringLiteral("Распаковка звуков..."));

	if (!installZipBytesAuto(data, expectSmilies, expectSounds, &err)) {
		_busy = false;
		_step = StepKind::None;
		Q_EMIT finished(false, err);
		return;
	}

	if (_step == StepKind::DownloadingSmilies) {
		_smiliesInstalledInBatch = countMatchingFiles(smiliesDir(), kSmileyExts);
		_step = StepKind::DownloadingSounds;
		startNextStep();
	} else {
		_soundsInstalledInBatch = countMatchingFiles(soundsDir(), kSoundExts);
		_busy = false;
		_step = StepKind::None;
		Q_EMIT progressChanged(100, QStringLiteral("Пак успешно установлен и применён!"));
		Q_EMIT packsChanged();
		Q_EMIT finished(true, QStringLiteral("Установлено: %1 смайлов Kolobok и %2 звуков QIP 2010.")
			.arg(countMatchingFiles(smiliesDir(), kSmileyExts))
			.arg(countMatchingFiles(soundsDir(), kSoundExts)));
	}
}

bool PackManager::installFromLocalZip(const QString &zipPath, QString *errorOut) {
	QFile f(zipPath);
	if (!f.open(QIODevice::ReadOnly)) {
		if (errorOut) *errorOut = QStringLiteral("Не удалось открыть архив: %1").arg(zipPath);
		return false;
	}
	const QByteArray data = f.readAll();
	const bool ok = installZipBytesAuto(data, false, false, errorOut);
	if (ok) {
		Q_EMIT packsChanged();
		Q_EMIT finished(true, QStringLiteral("Локальный архив успешно установлен."));
	}
	return ok;
}

bool PackManager::installZipBytesAuto(
		const QByteArray &zipBytes,
		bool expectSmilies,
		bool expectSounds,
		QString *errorOut) {
	if (_packsRootDir.isEmpty()) {
		if (errorOut) *errorOut = QStringLiteral("Не задана папка для паков.");
		return false;
	}
	QDir().mkpath(_packsRootDir);
	const QString stageDir = QDir(_packsRootDir).filePath(QStringLiteral("_staging"));
	QDir(stageDir).removeRecursively();
	QDir().mkpath(stageDir);

	if (!extractZipBytes(zipBytes, stageDir, errorOut)) {
		QDir(stageDir).removeRecursively();
		return false;
	}

	const int nSmilies = countMatchingFiles(stageDir, kSmileyExts);
	const int nSounds = countMatchingFiles(stageDir, kSoundExts);

	if (expectSmilies && nSmilies == 0) {
		QDir(stageDir).removeRecursively();
		if (errorOut) *errorOut = QStringLiteral("В архиве не найдены файлы смайлов (.gif / .png).");
		return false;
	}
	if (expectSounds && nSounds == 0) {
		QDir(stageDir).removeRecursively();
		if (errorOut) *errorOut = QStringLiteral("В архиве не найдены звуковые файлы (.wav / .mp3 / .ogg).");
		return false;
	}
	if (nSmilies == 0 && nSounds == 0) {
		QDir(stageDir).removeRecursively();
		if (errorOut) *errorOut = QStringLiteral("Архив не содержит ни смайлов (.gif), ни звуков (.wav/.mp3).");
		return false;
	}

	bool ok = true;
	if ((expectSmilies || (!expectSounds && nSmilies > 0)) && nSmilies > 0) {
		const QString sub = resolveContentSubdir(stageDir, kSmileyExts);
		ok = replaceDirectory(sub, smiliesDir(), errorOut);
	}
	if (ok && (expectSounds || (!expectSmilies && nSounds > 0)) && nSounds > 0) {
		const QString sub = resolveContentSubdir(stageDir, kSoundExts);
		ok = replaceDirectory(sub, soundsDir(), errorOut);
	}

	QDir(stageDir).removeRecursively();
	return ok;
}

bool PackManager::dirHasFilesWithExt(const QString &dir, const QStringList &exts) {
	QDir d(dir);
	for (const QFileInfo &fi : d.entryInfoList(QDir::Files)) {
		if (exts.contains(fi.suffix().toLower())) {
			return true;
		}
	}
	return false;
}

QString PackManager::resolveContentSubdir(const QString &dir, const QStringList &exts) {
	if (dirHasFilesWithExt(dir, exts)) {
		return dir;
	}
	// If archive has a single nested folder like "QIP Infium Dark/", unwrap it.
	QDir d(dir);
	const auto subdirs = d.entryInfoList(QDir::NoDotAndDotDot | QDir::Dirs);
	for (const QFileInfo &sub : subdirs) {
		if (dirHasFilesWithExt(sub.absoluteFilePath(), exts)) {
			return sub.absoluteFilePath();
		}
	}
	return dir;
}

bool PackManager::replaceDirectory(const QString &srcDir, const QString &dstDir, QString *errorOut) {
	QDir(dstDir).removeRecursively();
	if (!copyDirRecursive(srcDir, dstDir)) {
		if (errorOut) *errorOut = QStringLiteral("Ошибка копирования файлов пака в %1").arg(dstDir);
		return false;
	}
	return true;
}

bool PackManager::extractZipFile(const QString &zipPath, const QString &targetDir, QString *errorOut, qint64 maxEntryBytes) {
	QFile f(zipPath);
	if (!f.open(QIODevice::ReadOnly)) {
		if (errorOut) *errorOut = QStringLiteral("Не удалось прочитать ZIP файл: %1").arg(zipPath);
		return false;
	}
	return extractZipBytes(f.readAll(), targetDir, errorOut, maxEntryBytes);
}

bool PackManager::extractZipBytes(const QByteArray &zipBytes, const QString &targetDir, QString *errorOut, qint64 maxEntryBytes) {
	if (zipBytes.isEmpty()) {
		if (errorOut) *errorOut = QStringLiteral("Пустой ZIP архив.");
		return false;
	}
	QDir().mkpath(targetDir);
	const QString cleanRoot = QDir::cleanPath(targetDir);

#ifndef NOSTALGY_SANDBOX_BUILD
	zlib::FileToRead zip(zipBytes);
	if (zip.goToFirstFile() != UNZ_OK) {
		if (errorOut) *errorOut = QStringLiteral("Повреждённый или неподдерживаемый ZIP архив.");
		return false;
	}
	const qint64 entryLimit = maxEntryBytes > 0 ? maxEntryBytes : (25LL * 1024 * 1024);
	do {
		const QString rawName = zip.getCurrentFileName();
		QString relName = rawName;
		relName.replace(QLatin1Char('\\'), QLatin1Char('/'));
		if (relName.endsWith(QLatin1Char('/'))) {
			const QString dirPath = QDir::cleanPath(cleanRoot + QLatin1Char('/') + relName);
			if (dirPath == cleanRoot || dirPath.startsWith(cleanRoot + QLatin1Char('/'))) {
				QDir().mkpath(dirPath);
			}
		} else {
			const QString outPath = QDir::cleanPath(cleanRoot + QLatin1Char('/') + relName);
			if (!outPath.startsWith(cleanRoot + QLatin1Char('/'))) {
				if (errorOut) *errorOut = QStringLiteral("Небезопасный путь в архиве: %1").arg(rawName);
				return false;
			}
			const QByteArray content = zip.readCurrentFileContent(entryLimit);
			if (zip.error() != UNZ_OK) {
				if (errorOut) *errorOut = QStringLiteral("Ошибка чтения файла в архиве: %1").arg(rawName);
				return false;
			}
			QDir().mkpath(QFileInfo(outPath).absolutePath());
			QFile out(outPath);
			if (!out.open(QIODevice::WriteOnly) || out.write(content) != content.size()) {
				if (errorOut) *errorOut = QStringLiteral("Не удалось записать файл: %1").arg(outPath);
				return false;
			}
		}
		const auto next = zip.goToNextFile();
		if (next == UNZ_END_OF_LIST_OF_FILE) {
			break;
		}
		if (next != UNZ_OK) {
			if (errorOut) *errorOut = QStringLiteral("Ошибка перехода к следующему файлу ZIP.");
			return false;
		}
	} while (true);
	return true;
#else
	const QString tmpZip = QDir(cleanRoot).filePath(QStringLiteral("__tmp_extract.zip"));
	{
		QFile f(tmpZip);
		if (!f.open(QIODevice::WriteOnly) || f.write(zipBytes) != zipBytes.size()) {
			if (errorOut) *errorOut = QStringLiteral("Не удалось сохранить временный архив.");
			return false;
		}
	}
	QProcess proc;
	proc.start(QStringLiteral("tar"), { QStringLiteral("-xf"), tmpZip, QStringLiteral("-C"), cleanRoot });
	const bool ok = proc.waitForFinished(15000) && (proc.exitStatus() == QProcess::NormalExit) && (proc.exitCode() == 0);
	QFile::remove(tmpZip);
	if (!ok && errorOut) {
		*errorOut = QStringLiteral("Не удалось распаковать архив (tar exit=%1)").arg(proc.exitCode());
	}
	return ok;
#endif
}

} // namespace Nostalgy
