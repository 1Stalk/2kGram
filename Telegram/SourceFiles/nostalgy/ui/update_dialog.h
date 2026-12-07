#pragma once

#include <QtWidgets/QDialog>

class QLabel;
class QProgressBar;
class QPushButton;
class QTextBrowser;

namespace Nostalgy {

class UpdateManager;
struct UpdateReleaseInfo;

class UpdateDialog : public QDialog {
	Q_OBJECT

public:
	explicit UpdateDialog(UpdateManager *updateManager, QWidget *parent = nullptr);

Q_SIGNALS:
	void skipVersionRequested(const QString &version);

private:
	void setupUi();
	void refreshFromManager();
	void updateProgress(qint64 received, qint64 total);

	UpdateManager *_manager = nullptr;
	QLabel *_versionLabel = nullptr;
	QLabel *_statusLabel = nullptr;
	QLabel *_metaLabel = nullptr;
	QTextBrowser *_changelogBrowser = nullptr;
	QProgressBar *_progressBar = nullptr;
	QPushButton *_btnPrimary = nullptr;
	QPushButton *_btnCheck = nullptr;
	QPushButton *_btnSkip = nullptr;
	QPushButton *_btnOpenGitHub = nullptr;
	QPushButton *_btnClose = nullptr;
};

} // namespace Nostalgy
