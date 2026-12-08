#pragma once

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QStringList>

class QNetworkAccessManager;
class QNetworkReply;

namespace Nostalgy {

struct PackStatus {
	bool smiliesInstalled = false;
	int smiliesCount = 0;
	QString smiliesName;
	bool soundsInstalled = false;
	int soundsCount = 0;
	QString soundsName;
	bool skinInstalled = false;
	int skinFilesCount = 0;
	QString skinName;

	[[nodiscard]] bool isAnyInstalled() const {
		return smiliesInstalled || soundsInstalled || skinInstalled;
	}
};

class PackManager final : public QObject {
	Q_OBJECT

public:
	static constexpr auto kDefaultSmiliesUrl = "http://smajlici.qipim.cz/download/QIP_Infium_Dark.zip";
	static constexpr auto kDefaultSoundsUrl = "https://www.dropbox.com/scl/fi/ph016hvbes4r28l77au96/sounds.zip?rlkey=yaxamyxcexqtoid7ncxa3zsih&st=u5ik4xp6&dl=1";
	static constexpr auto kDefaultSkinUrl = "https://www.dropbox.com/scl/fi/8j019mckx38ab9mrat2cf/skin_qip2005.zip?rlkey=l8h5zt9guhptmntgd84nrlzc7&st=f82tirsd&dl=1";

	explicit PackManager(QString packsRootDir, QObject *parent = nullptr);
	~PackManager() override;

	void setPacksRootDir(const QString &dir);
	[[nodiscard]] QString packsRootDir() const { return _packsRootDir; }
	[[nodiscard]] QString smiliesDir() const;
	[[nodiscard]] QString soundsDir() const;
	[[nodiscard]] QString skinDir() const;

	[[nodiscard]] PackStatus status() const;
	[[nodiscard]] bool isBusy() const { return _busy; }

	// Downloads and installs Kolobok smilies, QIP 2010 sounds & QIP 2005 skin with one call.
	void downloadAndInstallDefaults(
		const QString &smiliesUrl = QString::fromLatin1(kDefaultSmiliesUrl),
		const QString &soundsUrl = QString::fromLatin1(kDefaultSoundsUrl),
		const QString &skinUrl = QString::fromLatin1(kDefaultSkinUrl));

	// Installs a local .zip archive (auto-detects whether it holds smilies, sounds, or both).
	bool installFromLocalZip(const QString &zipPath, QString *errorOut = nullptr);

	// Extracts a zip byte buffer into targetDir safely (Zip Slip guard).
	static bool extractZipBytes(
		const QByteArray &zipBytes,
		const QString &targetDir,
		QString *errorOut = nullptr,
		qint64 maxEntryBytes = 25LL * 1024 * 1024);
	static bool extractZipFile(
		const QString &zipPath,
		const QString &targetDir,
		QString *errorOut = nullptr,
		qint64 maxEntryBytes = 25LL * 1024 * 1024);

Q_SIGNALS:
	void progressChanged(int percent, const QString &stageText);
	void finished(bool ok, const QString &message);
	void packsChanged();

private:
	enum class StepKind {
		None,
		DownloadingSmilies,
		DownloadingSounds,
		DownloadingSkin,
	};

	void startNextStep();
	void startDownload(const QString &urlStr, const QString &stageLabel);
	void handleDownloadFinished(QNetworkReply *reply, const QByteArray &data, const QString &errStr);
	bool installZipBytesAuto(
		const QByteArray &zipBytes,
		bool expectSmilies,
		bool expectSounds,
		bool expectSkin,
		QString *errorOut);

	static bool dirHasFilesWithExt(const QString &dir, const QStringList &exts);
	static bool dirLooksLikeSkin(const QString &dir);
	static QString resolveContentSubdir(const QString &dir, const QStringList &exts);
	static QString resolveSkinSubdir(const QString &dir);
	static bool replaceDirectory(const QString &srcDir, const QString &dstDir, QString *errorOut);

	QString _packsRootDir;
	QNetworkAccessManager *_nam = nullptr;
	bool _busy = false;
	StepKind _step = StepKind::None;
	QString _pendingSmiliesUrl;
	QString _pendingSoundsUrl;
	QString _pendingSkinUrl;
	int _smiliesInstalledInBatch = 0;
	int _soundsInstalledInBatch = 0;
	int _skinFilesInstalledInBatch = 0;
};

} // namespace Nostalgy
