#include "nostalgy/ui/pack_setup_dialog.h"

#include "nostalgy/packs/pack_manager.h"
#include "nostalgy/packs/sound_manager.h"
#include "nostalgy/ui/theme.h"
#include "nostalgy/ui/widgets.h"

#include <QtWidgets/QFileDialog>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QRadioButton>
#include <QtWidgets/QVBoxLayout>

namespace Nostalgy {

PackSetupDialog::PackSetupDialog(PackManager *packManager, SoundManager *soundManager, QWidget *parent)
: QDialog(parent)
, _packManager(packManager)
, _soundManager(soundManager) {
	setupUi();
	refreshStatusLabel();

	if (_soundManager) {
		connect(_soundManager, &SoundManager::packReloaded, this, &PackSetupDialog::refreshStatusLabel);
	}

	if (_packManager) {
		connect(_packManager, &PackManager::progressChanged, this, [this](int pct, const QString &text) {
			_progressBar->setVisible(true);
			_progressBar->setValue(pct);
			_progressLabel->setText(text);
		});
		connect(_packManager, &PackManager::finished, this, [this](bool ok, const QString &msg) {
			setBusyUi(false);
			_progressBar->setVisible(true);
			_progressBar->setValue(ok ? 100 : 0);
			_progressLabel->setText(msg);
			_progressLabel->setStyleSheet(ok
				? QStringLiteral("QLabel { color: #1B5E20; font-weight: bold; }")
				: QStringLiteral("QLabel { color: #B71C1C; font-weight: bold; }"));
			refreshStatusLabel();
			if (ok) {
				_btnClose->setText(QStringLiteral("Готово"));
			}
		});
		connect(_packManager, &PackManager::packsChanged, this, &PackSetupDialog::refreshStatusLabel);
	}
}

void PackSetupDialog::setupUi() {
	setWindowTitle(QStringLiteral("Первоначальная настройка NostalgyGram — Скин, смайлы и звуки"));
	setWindowIcon(Theme::icon(Theme::IconId::Smiley));
	setMinimumWidth(460);
	setMaximumWidth(460);
	setFont(Theme::uiFont(8, false));
	Theme::forceLightTitleBar(this);

	setStyleSheet(QStringLiteral(
		"QDialog { background: #F0F0F0; color: #000000; }"
		"QGroupBox { color: #000000; font-weight: bold; border: 1px solid #C0C0C0; margin-top: 8px; padding-top: 6px; }"
		"QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }"
		"QLabel { color: #000000; font-weight: normal; }"
		"QProgressBar { border: 1px solid #9A9A9A; background: #FFFFFF; height: 15px; text-align: center; font-family: 'Tahoma'; font-size: 8pt; }"
		"QProgressBar::chunk { background: #357EC9; }"
	));

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(10, 10, 10, 10);
	root->setSpacing(8);

	// Header strip
	auto *hdr = new QHBoxLayout();
	hdr->setSpacing(10);
	auto *logo = new QLabel(this);
	logo->setFixedSize(40, 40);
	logo->setAlignment(Qt::AlignCenter);
	logo->setStyleSheet(QStringLiteral("QLabel { background: #FFFFFF; border: 1px solid #B0B0B0; }"));
	logo->setPixmap(Theme::iconPixmap(Theme::IconId::AppLogoLarge, 34));
	hdr->addWidget(logo);

	auto *desc = new QLabel(
		QStringLiteral(
			"<b>Классический скин QIP 2005, анимированные смайлы Kolobok и звуки QIP 2010</b><br/>"
			"Эти файлы не вшиты в клиент из-за авторских прав, но вы можете скачать и "
			"применить готовые внешние паки одной кнопкой или подключить собственный архив .zip."),
		this);
	desc->setWordWrap(true);
	desc->setTextFormat(Qt::RichText);
	hdr->addWidget(desc, 1);
	root->addLayout(hdr);

	// Status & one-click setup box
	auto *box = new QGroupBox(QStringLiteral("Установка пользовательских паков"), this);
	auto *boxLay = new QVBoxLayout(box);
	boxLay->setContentsMargins(10, 12, 10, 10);
	boxLay->setSpacing(8);

	_statusBanner = new QLabel(box);
	_statusBanner->setWordWrap(true);
	_statusBanner->setStyleSheet(QStringLiteral(
		"QLabel { background: #FFFFFF; border: 1px solid #C4C4C4; padding: 5px 8px; color: #203040; }"
	));
	boxLay->addWidget(_statusBanner);

	_btnDownload = new QipActionButton(
		QStringLiteral("Скачать и применить пак (Скин QIP 2005 + Колобки + звуки)"),
		box);
	_btnDownload->setFixedHeight(28);
	_btnDownload->setIcon(Theme::icon(Theme::IconId::Smiley));
	_btnDownload->setFont(Theme::uiFont(8, true));
	connect(_btnDownload, &QPushButton::clicked, this, [this] {
		if (!_packManager) return;
		_progressLabel->setStyleSheet(QStringLiteral("QLabel { color: #405060; }"));
		setBusyUi(true);
		_packManager->downloadAndInstallDefaults();
	});
	boxLay->addWidget(_btnDownload);

	_progressBar = new QProgressBar(box);
	_progressBar->setRange(0, 100);
	_progressBar->setValue(0);
	_progressBar->setVisible(false);
	boxLay->addWidget(_progressBar);

	_progressLabel = new QLabel(QStringLiteral("Нажмите кнопку выше для автоматической загрузки и настройки."), box);
	_progressLabel->setWordWrap(true);
	_progressLabel->setStyleSheet(QStringLiteral("QLabel { color: #506070; }"));
	boxLay->addWidget(_progressLabel);

	root->addWidget(box, 1);

	// Incoming sound choice box (visible once sound pack is installed)
	_soundStyleBox = new QGroupBox(QStringLiteral("Звук входящего сообщения"), this);
	auto *sndRow = new QHBoxLayout(_soundStyleBox);
	sndRow->setContentsMargins(10, 10, 10, 8);
	sndRow->setSpacing(14);
	_rbUhOh = new QRadioButton(QStringLiteral("«Uh-oh!» (ICQ — sndUhOh)"), _soundStyleBox);
	_rbQipSwish = new QRadioButton(QStringLiteral("Классический QIP 2010 (sndIncMsg)"), _soundStyleBox);
	const bool curUhOh = _soundManager ? _soundManager->useUhOhIncoming() : true;
	_rbUhOh->setChecked(curUhOh);
	_rbQipSwish->setChecked(!curUhOh);

	connect(_rbUhOh, &QRadioButton::clicked, this, [this] {
		if (_soundManager) {
			_soundManager->setUseUhOhIncoming(true);
			_soundManager->playIncomingVariant(true, true);
		}
		Q_EMIT incomingSoundVariantChanged(true);
	});
	connect(_rbQipSwish, &QRadioButton::clicked, this, [this] {
		if (_soundManager) {
			_soundManager->setUseUhOhIncoming(false);
			_soundManager->playIncomingVariant(false, true);
		}
		Q_EMIT incomingSoundVariantChanged(false);
	});

	sndRow->addWidget(_rbUhOh);
	sndRow->addWidget(_rbQipSwish);
	sndRow->addStretch(1);
	_soundStyleBox->setVisible(false);
	root->addWidget(_soundStyleBox);

	// Bottom row: local .zip + Skip/Done
	auto *foot = new QHBoxLayout();
	foot->setSpacing(6);

	_btnLocalZip = new QipActionButton(QStringLiteral("Установить из .zip..."), this);
	_btnLocalZip->setFixedWidth(138);
	_btnLocalZip->setIcon(Theme::icon(Theme::IconId::SaveChat));
	connect(_btnLocalZip, &QPushButton::clicked, this, [this] {
		if (!_packManager) return;
		const QString path = QFileDialog::getOpenFileName(
			this,
			QStringLiteral("Выбрать архив со смайлами или звуками"),
			QString(),
			QStringLiteral("ZIP-архивы (*.zip);;Все файлы (*.*)"));
		if (path.isEmpty()) return;
		QString err;
		if (!_packManager->installFromLocalZip(path, &err)) {
			_progressLabel->setStyleSheet(QStringLiteral("QLabel { color: #B71C1C; font-weight: bold; }"));
			_progressLabel->setText(err);
		} else {
			_progressLabel->setStyleSheet(QStringLiteral("QLabel { color: #1B5E20; font-weight: bold; }"));
			_progressLabel->setText(QStringLiteral("Локальный архив успешно установлен и применён!"));
			_btnClose->setText(QStringLiteral("Готово"));
			refreshStatusLabel();
		}
	});
	foot->addWidget(_btnLocalZip);
	foot->addStretch(1);

	_btnClose = new QipActionButton(QStringLiteral("Пропустить"), this);
	_btnClose->setFixedWidth(92);
	connect(_btnClose, &QPushButton::clicked, this, &QDialog::accept);
	foot->addWidget(_btnClose);

	root->addLayout(foot);
}

void PackSetupDialog::setBusyUi(bool busy) {
	if (_btnDownload) _btnDownload->setEnabled(!busy);
	if (_btnLocalZip) _btnLocalZip->setEnabled(!busy);
}

void PackSetupDialog::refreshStatusLabel() {
	if (!_packManager || !_statusBanner) return;
	const auto st = _packManager->status();
	const QString skLine = st.skinInstalled
		? QStringLiteral("<b style='color:#1B5E20;'>%1</b>").arg(st.skinName.toHtmlEscaped())
		: QStringLiteral("<span style='color:#777777;'>не установлен</span>");
	const QString smLine = st.smiliesInstalled
		? QStringLiteral("<b style='color:#1B5E20;'>%1</b>").arg(st.smiliesName.toHtmlEscaped())
		: QStringLiteral("<span style='color:#777777;'>не установлен</span>");
	const QString snLine = st.soundsInstalled
		? QStringLiteral("<b style='color:#1B5E20;'>%1</b>").arg(st.soundsName.toHtmlEscaped())
		: QStringLiteral("<span style='color:#777777;'>не установлен</span>");
	_statusBanner->setText(
		QStringLiteral("Скин: %1<br/>Смайлы: %2 &nbsp;|&nbsp; Звуки: %3").arg(skLine, smLine, snLine));
	setWindowIcon(Theme::icon(Theme::IconId::Smiley));
	if (_btnDownload) _btnDownload->setIcon(Theme::icon(Theme::IconId::Smiley));
	if (_btnLocalZip) _btnLocalZip->setIcon(Theme::icon(Theme::IconId::SaveChat));
	if (_soundStyleBox) {
		const bool showChoice = st.soundsInstalled
			&& (_soundManager ? (_soundManager->hasIncomingUhOh() || _soundManager->hasIncomingQip()) : true);
		_soundStyleBox->setVisible(showChoice);
		if (_soundManager) {
			const bool curUhOh = _soundManager->useUhOhIncoming();
			_rbUhOh->setChecked(curUhOh);
			_rbQipSwish->setChecked(!curUhOh);
			if (_rbUhOh) _rbUhOh->setEnabled(_soundManager->hasIncomingUhOh());
			if (_rbQipSwish) _rbQipSwish->setEnabled(_soundManager->hasIncomingQip());
		}
	}
	adjustSize();
	if (st.skinInstalled && st.smiliesInstalled && st.soundsInstalled && !_packManager->isBusy()) {
		_btnClose->setText(QStringLiteral("Готово"));
	}
}

} // namespace Nostalgy
