#pragma once

#include "nostalgy/model/version.h"

#include <QtCore/QObject>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <optional>

class QFile;
class QNetworkAccessManager;
class QNetworkReply;

namespace Nostalgy {

struct UpdateReleaseInfo {
	QString tagName;
	QString version;
	QString title;
	QString changelog;
	QString htmlUrl;
	QString publishedAt;
	QString assetName;
	QString assetDownloadUrl;
	qint64 assetSize = 0;
	QString expectedSha256;
	bool sha256Verified = false;
	QString payloadDir;
	QString updaterScriptPath;
};

class UpdateManager : public QObject {
	Q_OBJECT

public:
	enum class State {
		Idle,
		Checking,
		UpToDate,
		UpdateAvailable,
		Downloading,
		Verifying,
		ReadyToInstall,
		Error,
	};

	struct SemVer {
		int major = 0;
		int minor = 0;
		int patch = 0;
		QString preRelease;
		bool valid = false;
	};

	explicit UpdateManager(const QString &workRootDir = QString(), QObject *parent = nullptr);
	~UpdateManager() override;

	void setWorkRootDir(const QString &dir);
	[[nodiscard]] QString workRootDir() const { return _workRootDir; }

	void setFeedUrl(const QString &url);
	[[nodiscard]] QString feedUrl() const;

	void setCurrentVersion(const QString &ver);
	[[nodiscard]] QString currentVersion() const { return _currentVersion; }

	[[nodiscard]] State state() const { return _state; }
	[[nodiscard]] QString statusMessage() const { return _statusMessage; }
	[[nodiscard]] const UpdateReleaseInfo &releaseInfo() const { return _release; }
	[[nodiscard]] bool lastCheckWasManual() const { return _lastManualCheck; }
	[[nodiscard]] bool isBusy() const;

	void checkForUpdates(bool manual = true);
	void downloadAndPrepareUpdate();
	void cancelDownload();
	bool installAndRestart(bool dryRun = false, const QString &targetAppDirOverride = QString());

	// Pure testable helpers
	[[nodiscard]] static SemVer parseSemVer(const QString &versionStr);
	[[nodiscard]] static int compareSemVer(const SemVer &a, const SemVer &b);
	[[nodiscard]] static bool isVersionNewer(const QString &remoteTag, const QString &localVersion);
	[[nodiscard]] static std::optional<UpdateReleaseInfo> parseReleaseJson(
		const QByteArray &jsonBytes,
		QString *errorOut = nullptr);
	[[nodiscard]] static QString extractSha256FromText(const QString &text, const QString &assetName);
	[[nodiscard]] static QString computeFileSha256(const QString &filePath);
	[[nodiscard]] static QString findPayloadRootDir(const QString &extractDir);
	[[nodiscard]] static QString buildPowerShellUpdaterScript(
		qint64 waitPid,
		const QString &payloadDir,
		const QString &targetAppDir,
		const QString &workRootToClean,
		const QString &exeName,
		const QStringList &restartArgs);

Q_SIGNALS:
	void stateChanged(State state, const QString &message);
	void downloadProgress(qint64 receivedBytes, qint64 totalBytes);
	void updateAvailable(const UpdateReleaseInfo &info, bool manualCheck);
	void readyToInstall(const UpdateReleaseInfo &info);
	void restartRequested();

private:
	void setState(State next, const QString &msg);
	void ensureNetwork();
	void abortActiveReply();
	void handleCheckReply(QNetworkReply *reply, bool manual);
	void handleDownloadReadyRead();
	void handleDownloadFinished(QNetworkReply *reply);
	bool verifyAndExtractArchive(const QString &zipPath, QString *errorOut);

	QString _workRootDir;
	QString _feedUrl;
	QString _currentVersion;
	State _state = State::Idle;
	QString _statusMessage;
	UpdateReleaseInfo _release;
	bool _lastManualCheck = false;

	QNetworkAccessManager *_nam = nullptr;
	QNetworkReply *_activeReply = nullptr;
	QFile *_downloadFile = nullptr;
	QString _downloadFilePath;
};

} // namespace Nostalgy
