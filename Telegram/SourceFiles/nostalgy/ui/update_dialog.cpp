#include "nostalgy/ui/update_dialog.h"

#include "nostalgy/model/version.h"
#include "nostalgy/packs/update_manager.h"
#include "nostalgy/ui/theme.h"
#include "nostalgy/ui/widgets.h"

#include <QtCore/QUrl>
#include <QtGui/QDesktopServices>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QTextBrowser>
#include <QtWidgets/QVBoxLayout>

namespace Nostalgy {
namespace {

QString formatSizeMb(qint64 bytes) {
	if (bytes <= 0) {
		return QString();
	}
	const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
	return QStringLiteral("%1 МБ").arg(mb, 0, 'f', 1);
}

} // namespace

UpdateDialog::UpdateDialog(UpdateManager *updateManager, QWidget *parent)
: QDialog(parent)
, _manager(updateManager) {
	setupUi();

	if (_manager) {
		connect(_manager, &UpdateManager::stateChanged, this, [this] {
			refreshFromManager();
		});
		connect(_manager, &UpdateManager::downloadProgress, this, &UpdateDialog::updateProgress);
	}

	refreshFromManager();
}

void UpdateDialog::setupUi() {
	setWindowTitle(QStringLiteral("Обновление NostalgyGram"));
	setWindowIcon(Theme::icon(Theme::IconId::AppLogo));
	setMinimumWidth(470);
	setMaximumWidth(520);
	setFont(Theme::uiFont(8, false));
	Theme::forceLightTitleBar(this);

	setStyleSheet(QStringLiteral(
		"QDialog { background: #F0F0F0; color: #000000; }"
		"QGroupBox { color: #000000; font-weight: bold; border: 1px solid #C0C0C0; margin-top: 8px; padding-top: 6px; }"
		"QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }"
		"QLabel { color: #000000; font-weight: normal; }"
		"QTextBrowser { background: #FFFFFF; color: #000000; border: 1px solid #9A9A9A; padding: 4px; font-family: 'Tahoma'; font-size: 8pt; }"
		"QProgressBar { border: 1px solid #9A9A9A; background: #FFFFFF; height: 16px; text-align: center; font-family: 'Tahoma'; font-size: 8pt; }"
		"QProgressBar::chunk { background: #357EC9; }"
	));

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(10, 10, 10, 10);
	root->setSpacing(8);

	// Header
	auto *hdr = new QHBoxLayout();
	hdr->setSpacing(10);
	auto *iconLbl = new QLabel(this);
	iconLbl->setPixmap(Theme::icon(Theme::IconId::AppLogo).pixmap(32, 32));
	iconLbl->setFixedSize(40, 40);
	iconLbl->setAlignment(Qt::AlignCenter);
	iconLbl->setStyleSheet(QStringLiteral("QLabel { background: #FFFFFF; border: 1px solid #A0A0A0; }"));
	hdr->addWidget(iconLbl, 0, Qt::AlignTop);

	auto *titleCol = new QVBoxLayout();
	titleCol->setSpacing(2);
	auto *title = new QLabel(QStringLiteral("<b>Обновление клиента NostalgyGramDesktop</b>"), this);
	_versionLabel = new QLabel(this);
	_statusLabel = new QLabel(this);
	_statusLabel->setWordWrap(true);
	titleCol->addWidget(title);
	titleCol->addWidget(_versionLabel);
	titleCol->addWidget(_statusLabel);
	hdr->addLayout(titleCol, 1);
	root->addLayout(hdr);

	// Release notes box
	auto *gbNotes = new QGroupBox(QStringLiteral("Информация о релизе"), this);
	auto *notesLay = new QVBoxLayout(gbNotes);
	notesLay->setSpacing(5);

	_metaLabel = new QLabel(gbNotes);
	_metaLabel->setStyleSheet(QStringLiteral("QLabel { color: #505050; }"));
	_metaLabel->setWordWrap(true);
	notesLay->addWidget(_metaLabel);

	_changelogBrowser = new QTextBrowser(gbNotes);
	_changelogBrowser->setOpenExternalLinks(true);
	_changelogBrowser->setFixedHeight(140);
	notesLay->addWidget(_changelogBrowser);

	_progressBar = new QProgressBar(gbNotes);
	_progressBar->setRange(0, 100);
	_progressBar->setValue(0);
	_progressBar->setVisible(false);
	notesLay->addWidget(_progressBar);

	root->addWidget(gbNotes);

	// Primary action strip
	auto *actRow = new QHBoxLayout();
	actRow->setSpacing(6);

	_btnPrimary = new QipActionButton(QStringLiteral("Скачать и обновить"), this);
	_btnPrimary->setMinimumHeight(26);
	connect(_btnPrimary, &QPushButton::clicked, this, [this] {
		if (!_manager) return;
		switch (_manager->state()) {
		case UpdateManager::State::UpdateAvailable:
		case UpdateManager::State::Error:
			if (!_manager->releaseInfo().assetDownloadUrl.isEmpty()) {
				_manager->downloadAndPrepareUpdate();
			} else {
				_manager->checkForUpdates(true);
			}
			break;
		case UpdateManager::State::ReadyToInstall:
			_manager->installAndRestart(false);
			break;
		case UpdateManager::State::Idle:
		case UpdateManager::State::UpToDate:
			_manager->checkForUpdates(true);
			break;
		case UpdateManager::State::Downloading:
			_manager->cancelDownload();
			break;
		default:
			break;
		}
	});
	actRow->addWidget(_btnPrimary, 1);

	_btnCheck = new QipActionButton(QStringLiteral("Проверить"), this);
	_btnCheck->setMinimumHeight(26);
	_btnCheck->setFixedWidth(92);
	connect(_btnCheck, &QPushButton::clicked, this, [this] {
		if (_manager && !_manager->isBusy()) {
			_manager->checkForUpdates(true);
		}
	});
	actRow->addWidget(_btnCheck);

	root->addLayout(actRow);

	// Footer strip
	auto *foot = new QHBoxLayout();
	foot->setSpacing(6);

	_btnOpenGitHub = new QipActionButton(QStringLiteral("Открыть GitHub..."), this);
	_btnOpenGitHub->setFixedWidth(122);
	connect(_btnOpenGitHub, &QPushButton::clicked, this, [this] {
		const QString url = (_manager && !_manager->releaseInfo().htmlUrl.isEmpty())
			? _manager->releaseInfo().htmlUrl
			: QString::fromLatin1(kReleasesPageUrl);
		QDesktopServices::openUrl(QUrl(url));
	});
	foot->addWidget(_btnOpenGitHub);

	_btnSkip = new QipActionButton(QStringLiteral("Пропустить версию"), this);
	_btnSkip->setFixedWidth(134);
	connect(_btnSkip, &QPushButton::clicked, this, [this] {
		if (_manager && !_manager->releaseInfo().version.isEmpty()) {
			Q_EMIT skipVersionRequested(_manager->releaseInfo().version);
		}
		reject();
	});
	foot->addWidget(_btnSkip);

	foot->addStretch(1);

	_btnClose = new QipActionButton(QStringLiteral("Закрыть"), this);
	_btnClose->setFixedWidth(84);
	connect(_btnClose, &QPushButton::clicked, this, &QDialog::reject);
	foot->addWidget(_btnClose);

	root->addLayout(foot);
}

void UpdateDialog::updateProgress(qint64 received, qint64 total) {
	_progressBar->setVisible(true);
	if (total > 0) {
		const int pct = qBound(0, static_cast<int>((received * 100) / total), 100);
		_progressBar->setRange(0, 100);
		_progressBar->setValue(pct);
		_progressBar->setFormat(QStringLiteral("%1% (%2 / %3)")
			.arg(pct)
			.arg(formatSizeMb(received), formatSizeMb(total)));
	} else {
		_progressBar->setRange(0, 0);
	}
}

void UpdateDialog::refreshFromManager() {
	if (!_manager) {
		return;
	}
	const auto st = _manager->state();
	const auto &rel = _manager->releaseInfo();
	const QString curVer = _manager->currentVersion();

	if (!rel.version.isEmpty() && UpdateManager::isVersionNewer(rel.version, curVer)) {
		_versionLabel->setText(QStringLiteral("Текущая версия: <b>v%1</b>  →  Доступна: <b style='color:#1B5E20'>v%2</b>")
			.arg(curVer.toHtmlEscaped(), rel.version.toHtmlEscaped()));
	} else {
		_versionLabel->setText(QStringLiteral("Установлена версия: <b>v%1</b>")
			.arg(curVer.toHtmlEscaped()));
	}

	_statusLabel->setText(_manager->statusMessage().isEmpty()
		? QStringLiteral("Источник обновлений: GitHub Releases (NostalgyGramDesktop).")
		: _manager->statusMessage());

	QString statusColor = QStringLiteral("#404040");
	if (st == UpdateManager::State::UpdateAvailable || st == UpdateManager::State::ReadyToInstall || st == UpdateManager::State::UpToDate) {
		statusColor = QStringLiteral("#1B5E20");
	} else if (st == UpdateManager::State::Error) {
		statusColor = QStringLiteral("#B71C1C");
	}
	_statusLabel->setStyleSheet(QStringLiteral("QLabel { color: %1; font-weight: bold; }").arg(statusColor));

	if (!rel.assetName.isEmpty()) {
		QStringList meta;
		meta << QStringLiteral("Файл: %1").arg(rel.assetName);
		if (rel.assetSize > 0) {
			meta << formatSizeMb(rel.assetSize);
		}
		if (!rel.expectedSha256.isEmpty()) {
			meta << (rel.sha256Verified
				? QStringLiteral("SHA-256 проверен ✓")
				: QStringLiteral("SHA-256: %1...").arg(rel.expectedSha256.left(12)));
		} else {
			meta << QStringLiteral("без SHA-256");
		}
		_metaLabel->setText(meta.join(QStringLiteral("  |  ")));
	} else {
		_metaLabel->setText(QStringLiteral("Репозиторий: %1").arg(QString::fromLatin1(kReleasesPageUrl)));
	}

	if (!rel.changelog.isEmpty()) {
		_changelogBrowser->setMarkdown(rel.changelog);
	} else if (st == UpdateManager::State::UpToDate) {
		_changelogBrowser->setPlainText(QStringLiteral("Вы используете актуальную сборку NostalgyGramDesktop."));
	} else {
		_changelogBrowser->setPlainText(QStringLiteral("Описание изменений появится после получения данных релиза с GitHub."));
	}

	_btnCheck->setEnabled(!_manager->isBusy());
	_btnSkip->setVisible(st == UpdateManager::State::UpdateAvailable);

	switch (st) {
	case UpdateManager::State::Checking:
		_progressBar->setVisible(true);
		_progressBar->setRange(0, 0);
		_btnPrimary->setEnabled(false);
		_btnPrimary->setText(QStringLiteral("Проверка..."));
		break;
	case UpdateManager::State::UpdateAvailable:
		_progressBar->setVisible(false);
		_btnPrimary->setEnabled(!rel.assetDownloadUrl.isEmpty());
		_btnPrimary->setText(rel.assetDownloadUrl.isEmpty()
			? QStringLiteral("Нет ZIP-архива для Windows x64")
			: QStringLiteral("Скачать и обновить"));
		break;
	case UpdateManager::State::Downloading:
		_progressBar->setVisible(true);
		_btnPrimary->setEnabled(true);
		_btnPrimary->setText(QStringLiteral("Отменить загрузку"));
		break;
	case UpdateManager::State::Verifying:
		_progressBar->setVisible(true);
		_progressBar->setRange(0, 0);
		_btnPrimary->setEnabled(false);
		_btnPrimary->setText(QStringLiteral("Проверка и распаковка..."));
		break;
	case UpdateManager::State::ReadyToInstall:
		_progressBar->setVisible(true);
		_progressBar->setRange(0, 100);
		_progressBar->setValue(100);
		_progressBar->setFormat(QStringLiteral("Готово к установке (100%)"));
		_btnPrimary->setEnabled(true);
		_btnPrimary->setText(QStringLiteral("Установить и перезапустить"));
		break;
	case UpdateManager::State::Error:
		_progressBar->setVisible(false);
		_btnPrimary->setEnabled(true);
		_btnPrimary->setText(!rel.assetDownloadUrl.isEmpty()
			? QStringLiteral("Повторить загрузку")
			: QStringLiteral("Повторить проверку"));
		break;
	case UpdateManager::State::Idle:
	case UpdateManager::State::UpToDate:
	default:
		_progressBar->setVisible(false);
		_btnPrimary->setEnabled(true);
		_btnPrimary->setText(QStringLiteral("Проверить обновления"));
		break;
	}
}

} // namespace Nostalgy
