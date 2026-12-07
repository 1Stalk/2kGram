#include "nostalgy/ui/preferences_dialog.h"

#include "nostalgy/model/version.h"
#include "nostalgy/ui/theme.h"
#include "nostalgy/ui/widgets.h"

#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QFrame>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QRadioButton>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QVBoxLayout>

namespace Nostalgy {

PreferencesDialog::PreferencesDialog(const SettingsSnapshot &initial, QWidget *parent)
: QDialog(parent)
, _initial(initial) {
	setupUi();
	loadFromSnapshot(_initial);
}

void PreferencesDialog::setupUi() {
	setWindowTitle(QStringLiteral("Настройки NostalgyGram"));
	setWindowIcon(Theme::icon(Theme::IconId::Preferences));
	resize(620, 455);
	setMinimumSize(580, 420);
	setFont(Theme::uiFont(8, false));
	Theme::forceLightTitleBar(this);

	setStyleSheet(QStringLiteral(
		"QDialog { background: #F0F0F0; color: #000000; }"
		"QListWidget { background: #FFFFFF; color: #000000; border: 1px solid #A0A0A0; font-family: 'Tahoma'; font-size: 8pt; }"
		"QListWidget::item { height: 24px; padding-left: 4px; }"
		"QListWidget::item:selected { background: #C8E2FC; color: #000000; border: 1px solid #357EC9; }"
		"QGroupBox { color: #000000; font-weight: bold; border: 1px solid #C8C8C8; margin-top: 8px; padding-top: 6px; }"
		"QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }"
		"QCheckBox, QLabel { color: #000000; font-weight: normal; font-family: 'Tahoma'; font-size: 8pt; }"
		"QLineEdit, QSpinBox, QComboBox { background: #FFFFFF; color: #000000; border: 1px solid #A0A0A0; padding: 2px 4px; font-family: 'Tahoma'; font-size: 8pt; }"
	));

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(8, 8, 8, 8);
	root->setSpacing(8);

	auto *body = new QHBoxLayout();
	body->setSpacing(8);

	// Left section list matching 03_preferences_general.png
	_nav = new QListWidget(this);
	_nav->setFixedWidth(156);
	_nav->setIconSize(QSize(16, 16));
	_nav->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

	struct SectionSpec {
		Theme::IconId icon;
		QString title;
	};
	const QVector<SectionSpec> sections = {
		{ Theme::IconId::AppLogo, QStringLiteral("Общие") },
		{ Theme::IconId::PrivacyList, QStringLiteral("Список контактов") },
		{ Theme::IconId::SendBtn, QStringLiteral("Сообщения") },
		{ Theme::IconId::SoundToggle, QStringLiteral("События и звуки") },
		{ Theme::IconId::StatusInvisible, QStringLiteral("AyuGram: Ghost Mode") },
		{ Theme::IconId::History, QStringLiteral("AyuGram: История") },
		{ Theme::IconId::CompactToggle, QStringLiteral("Интерфейс и скин") },
		{ Theme::IconId::Preferences, QStringLiteral("Подключение") },
	};
	for (const auto &sec : sections) {
		_nav->addItem(new QListWidgetItem(Theme::icon(sec.icon), sec.title));
	}
	body->addWidget(_nav);

	// Right column: recessed title bar + framed page container
	auto *rightCol = new QVBoxLayout();
	rightCol->setSpacing(6);

	_sectionHeader = new QLabel(QStringLiteral("Общие"), this);
	_sectionHeader->setFixedHeight(24);
	_sectionHeader->setAlignment(Qt::AlignCenter);
	_sectionHeader->setFont(Theme::uiFont(9, true));
	_sectionHeader->setStyleSheet(QStringLiteral(
		"QLabel { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #FBFBFB, stop:1 #EAEAEA); "
		"color: #202020; border: 1px solid #B0B0B0; }"
	));
	rightCol->addWidget(_sectionHeader);

	auto *pageFrame = new QFrame(this);
	pageFrame->setStyleSheet(QStringLiteral("QFrame#PageFrame { background: #F4F4F4; border: 1px solid #B0B0B0; }"));
	pageFrame->setObjectName(QStringLiteral("PageFrame"));
	auto *frameLay = new QVBoxLayout(pageFrame);
	frameLay->setContentsMargins(10, 8, 10, 8);

	_pages = new QStackedWidget(pageFrame);
	_pages->addWidget(buildGeneralPage());
	_pages->addWidget(buildContactListPage());
	_pages->addWidget(buildMessagingPage());
	_pages->addWidget(buildEventsPage());
	_pages->addWidget(buildGhostModePage());
	_pages->addWidget(buildAyuHistoryPage());
	_pages->addWidget(buildAppearancePage());
	_pages->addWidget(buildConnectionPage());
	frameLay->addWidget(_pages);

	rightCol->addWidget(pageFrame, 1);
	body->addLayout(rightCol, 1);
	root->addLayout(body, 1);

	connect(_nav, &QListWidget::currentRowChanged, this, [this](int row) {
		if (row >= 0 && row < _pages->count()) {
			_pages->setCurrentIndex(row);
			if (auto *item = _nav->item(row)) {
				_sectionHeader->setText(item->text());
			}
		}
	});
	_nav->setCurrentRow(0);

	// Bottom bar
	auto *foot = new QHBoxLayout();
	foot->setSpacing(6);

	auto *btnDefaults = new QipActionButton(QStringLiteral("По умолчанию"), this);
	btnDefaults->setFixedWidth(104);
	connect(btnDefaults, &QPushButton::clicked, this, [this] { loadFromSnapshot(SettingsSnapshot{}); });
	foot->addWidget(btnDefaults);

	auto *btnNative = new QipActionButton(QStringLiteral("Все настройки Telegram..."), this);
	btnNative->setFixedWidth(158);
	connect(btnNative, &QPushButton::clicked, this, &PreferencesDialog::openNativeTelegramSettingsRequested);
	foot->addWidget(btnNative);

	foot->addStretch(1);

	auto *btnOk = new QipActionButton(QStringLiteral("OK"), this);
	btnOk->setFixedWidth(78);
	connect(btnOk, &QPushButton::clicked, this, [this] {
		Q_EMIT settingsApplied(snapshot());
		accept();
	});
	foot->addWidget(btnOk);

	auto *btnCancel = new QipActionButton(QStringLiteral("Отмена"), this);
	btnCancel->setFixedWidth(78);
	connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
	foot->addWidget(btnCancel);

	auto *btnApply = new QipActionButton(QStringLiteral("Применить"), this);
	btnApply->setFixedWidth(84);
	connect(btnApply, &QPushButton::clicked, this, [this] {
		Q_EMIT settingsApplied(snapshot());
	});
	foot->addWidget(btnApply);

	root->addLayout(foot);
}

QWidget *PreferencesDialog::buildGeneralPage() {
	auto *w = new QWidget(this);
	auto *lay = new QVBoxLayout(w);
	lay->setContentsMargins(0, 0, 0, 0);
	lay->setSpacing(8);

	auto *gbOpt = new QGroupBox(QStringLiteral("Опции"), w);
	auto *l1 = new QVBoxLayout(gbOpt);
	l1->setSpacing(5);
	_cbAutostart = new QCheckBox(QStringLiteral("Запускать NostalgyGram при старте Windows"), gbOpt);
	_cbShowTray = new QCheckBox(QStringLiteral("Показывать иконку в системном трее"), gbOpt);
	_cbHideNative = new QCheckBox(QStringLiteral("Полностью скрывать оригинальное окно Telegram (Hidden Host)"), gbOpt);
	_cbDisableAds = new QCheckBox(QStringLiteral("Отключить рекламу в каналах (AyuGram)"), gbOpt);
	_cbDisableStories = new QCheckBox(QStringLiteral("Скрыть истории (Stories)"), gbOpt);
	_cbDisableLinkWarn = new QCheckBox(QStringLiteral("Не предупреждать при открытии внешних ссылок"), gbOpt);
	_cbAutoCheckUpdates = new QCheckBox(QStringLiteral("Автоматически проверять обновления NostalgyGram на GitHub"), gbOpt);
	l1->addWidget(_cbAutostart);
	l1->addWidget(_cbShowTray);
	l1->addWidget(_cbHideNative);
	l1->addWidget(_cbDisableAds);
	l1->addWidget(_cbDisableStories);
	l1->addWidget(_cbDisableLinkWarn);
	l1->addWidget(_cbAutoCheckUpdates);
	lay->addWidget(gbOpt);

	auto *gbInfo = new QGroupBox(QStringLiteral("Ядро, версия и обновления"), w);
	auto *l2 = new QVBoxLayout(gbInfo);
	auto *hint = new QLabel(
		QStringLiteral("NostalgyGramDesktop v%1 (ядро AyuGramDesktop: MTProto, звонки, медиавьюер, кэш).\n"
			"Облачные настройки Telegram (2FA, устройства, папки) доступны по кнопке\n«Все настройки Telegram...» внизу окна.")
			.arg(QString::fromLatin1(kAppVersion)),
		gbInfo);
	hint->setWordWrap(true);
	hint->setStyleSheet(QStringLiteral("QLabel { color: #505050; }"));
	l2->addWidget(hint);
	auto *btnUpdates = new QipActionButton(QStringLiteral("Проверить обновления NostalgyGram..."), gbInfo);
	btnUpdates->setFixedWidth(250);
	connect(btnUpdates, &QPushButton::clicked, this, &PreferencesDialog::checkUpdatesRequested);
	l2->addWidget(btnUpdates, 0, Qt::AlignLeft);
	lay->addWidget(gbInfo);
	lay->addStretch(1);
	return w;
}

QWidget *PreferencesDialog::buildContactListPage() {
	auto *w = new QWidget(this);
	auto *lay = new QVBoxLayout(w);
	lay->setContentsMargins(0, 0, 0, 0);

	auto *gb = new QGroupBox(QStringLiteral("Отображение списка контактов"), w);
	auto *l = new QVBoxLayout(gb);
	l->setSpacing(6);
	_cbShowOffline = new QCheckBox(QStringLiteral("Показывать контакты не в сети (Offline)"), gb);
	_cbShowGroups = new QCheckBox(QStringLiteral("Группировать контакты по группам / папкам Telegram"), gb);
	_cbShowCounters = new QCheckBox(QStringLiteral("Показывать счётчик онлайн-контактов в заголовке группы (3/4)"), gb);
	_cbSortRecent = new QCheckBox(QStringLiteral("Сортировать внутри групп по последнему сообщению (иначе по статусу)"), gb);
	l->addWidget(_cbShowOffline);
	l->addWidget(_cbShowGroups);
	l->addWidget(_cbShowCounters);
	l->addWidget(_cbSortRecent);
	lay->addWidget(gb);
	lay->addStretch(1);
	return w;
}

QWidget *PreferencesDialog::buildMessagingPage() {
	auto *w = new QWidget(this);
	auto *lay = new QVBoxLayout(w);
	lay->setContentsMargins(0, 0, 0, 0);

	auto *gb = new QGroupBox(QStringLiteral("Режим и поведение окна сообщений"), w);
	auto *form = new QFormLayout(gb);
	form->setSpacing(7);

	_cmbChatMode = new QComboBox(gb);
	_cmbChatMode->addItem(QStringLiteral("Общее окно с вкладками (по умолчанию)"), static_cast<int>(ChatWindowMode::Tabbed));
	_cmbChatMode->addItem(QStringLiteral("Отдельные окна для каждого диалога"), static_cast<int>(ChatWindowMode::Separate));
	form->addRow(QStringLiteral("Режим окон сообщений:"), _cmbChatMode);

	_cbCompactMode = new QCheckBox(QStringLiteral("Открывать чаты в компактном режиме (без шапки и нижней панели)"), gb);
	_cbSendOnEnter = new QCheckBox(QStringLiteral("Отправлять сообщение по Ctrl+Enter (классика; по умолчанию — Enter)"), gb);
	_cbShowSeconds = new QCheckBox(QStringLiteral("Показывать секунды во времени сообщений (HH:mm:ss)"), gb);
	_cbSimpleQuotes = new QCheckBox(QStringLiteral("Упрощённые цитаты и ответы (AyuGram)"), gb);
	_cbConvertSmiliesOnSend = new QCheckBox(QStringLiteral("Конвертировать коды QIP (:-)) в Unicode-эмодзи при отправке"), gb);
	_cbRenderEmojiAsKolobok = new QCheckBox(QStringLiteral("Показывать эмодзи друзей как анимированных колобков"), gb);
	form->addRow(_cbCompactMode);
	form->addRow(_cbSendOnEnter);
	form->addRow(_cbShowSeconds);
	form->addRow(_cbSimpleQuotes);
	form->addRow(_cbConvertSmiliesOnSend);
	form->addRow(_cbRenderEmojiAsKolobok);

	lay->addWidget(gb);
	lay->addStretch(1);
	return w;
}

QWidget *PreferencesDialog::buildEventsPage() {
	auto *w = new QWidget(this);
	auto *lay = new QVBoxLayout(w);
	lay->setContentsMargins(0, 0, 0, 0);
	lay->setSpacing(6);

	auto *gb = new QGroupBox(QStringLiteral("Всплывающие окна и уведомления"), w);
	auto *form = new QFormLayout(gb);
	form->setSpacing(5);

	_cbShowPopups = new QCheckBox(QStringLiteral("Показывать всплывающие уведомления QIP (салатово-жёлтый тост)"), gb);
	_spnPopupSec = new QSpinBox(gb);
	_spnPopupSec->setRange(1, 30);
	_spnPopupSec->setSuffix(QStringLiteral(" сек"));
	_cbNoNotifyDelay = new QCheckBox(QStringLiteral("Отключить задержку уведомлений (AyuGram)"), gb);
	_cbFlashUnread = new QCheckBox(QStringLiteral("Мигать иконкой конверта у непрочитанных контактов"), gb);

	form->addRow(_cbShowPopups);
	form->addRow(QStringLiteral("Время показа уведомления:"), _spnPopupSec);
	form->addRow(_cbNoNotifyDelay);
	form->addRow(_cbFlashUnread);
	lay->addWidget(gb);

	auto *gbSnd = new QGroupBox(QStringLiteral("Звуковые события QIP 2010"), w);
	auto *sndLay = new QVBoxLayout(gbSnd);
	sndLay->setSpacing(4);

	_cbPlaySounds = new QCheckBox(QStringLiteral("Включить звуки событий QIP (общий выключатель)"), gbSnd);
	_cbPlaySounds->setFont(Theme::uiFont(8, true));
	sndLay->addWidget(_cbPlaySounds);

	const auto addEventRow = [&](QCheckBox *&cb, const QString &label, SoundEvent ev) {
		auto *row = new QHBoxLayout();
		row->setContentsMargins(16, 0, 0, 0);
		row->setSpacing(6);
		cb = new QCheckBox(label, gbSnd);
		auto *btnPlay = new QipActionButton(QStringLiteral("▶"), gbSnd);
		btnPlay->setFixedSize(26, 20);
		btnPlay->setToolTip(QStringLiteral("Прослушать звук события"));
		connect(btnPlay, &QPushButton::clicked, this, [this, ev] {
			if (ev == SoundEvent::IncomingMessage && _rbIncomingUhOh) {
				Q_EMIT previewIncomingVariantRequested(_rbIncomingUhOh->isChecked());
			} else {
				Q_EMIT previewSoundRequested(ev);
			}
		});
		row->addWidget(cb, 1);
		row->addWidget(btnPlay);
		sndLay->addLayout(row);
	};

	addEventRow(_cbSoundIncoming, QStringLiteral("Входящее сообщение"), SoundEvent::IncomingMessage);

	auto *inVarRow = new QHBoxLayout();
	inVarRow->setContentsMargins(34, 0, 0, 2);
	inVarRow->setSpacing(12);
	_rbIncomingUhOh = new QRadioButton(QStringLiteral("«Uh-oh!» ICQ (sndUhOh)"), gbSnd);
	_rbIncomingQip = new QRadioButton(QStringLiteral("QIP 2010 (sndIncMsg)"), gbSnd);
	connect(_rbIncomingUhOh, &QRadioButton::clicked, this, [this] {
		Q_EMIT previewIncomingVariantRequested(true);
	});
	connect(_rbIncomingQip, &QRadioButton::clicked, this, [this] {
		Q_EMIT previewIncomingVariantRequested(false);
	});
	inVarRow->addWidget(_rbIncomingUhOh);
	inVarRow->addWidget(_rbIncomingQip);
	inVarRow->addStretch(1);
	sndLay->addLayout(inVarRow);

	addEventRow(_cbSoundOutgoing, QStringLiteral("Исходящее сообщение (sndMsgSent)"), SoundEvent::OutgoingMessage);
	addEventRow(_cbSoundOnline,   QStringLiteral("Контакт вошёл в сеть (sndOnline)"), SoundEvent::ContactOnline);
	addEventRow(_cbSoundStartup,  QStringLiteral("Запуск и подключение (sndStartup)"), SoundEvent::Startup);

	auto *packRow = new QHBoxLayout();
	packRow->setContentsMargins(0, 4, 0, 0);
	auto *btnPacks = new QipActionButton(QStringLiteral("Скачать / настроить пак смайлов и звуков..."), gbSnd);
	btnPacks->setIcon(Theme::icon(Theme::IconId::Smiley));
	connect(btnPacks, &QPushButton::clicked, this, &PreferencesDialog::packSetupRequested);
	packRow->addWidget(btnPacks);
	packRow->addStretch(1);
	sndLay->addLayout(packRow);

	lay->addWidget(gbSnd);
	lay->addStretch(1);
	return w;
}

QWidget *PreferencesDialog::buildGhostModePage() {
	auto *w = new QWidget(this);
	auto *lay = new QVBoxLayout(w);
	lay->setContentsMargins(0, 0, 0, 0);
	lay->setSpacing(8);

	auto *gb = new QGroupBox(QStringLiteral("Режим призрака (связан со статусом «Невидимый»)"), w);
	auto *l = new QVBoxLayout(gb);
	l->setSpacing(5);

	_cbGhostActive = new QCheckBox(QStringLiteral("Включить Ghost Mode сейчас (статус «Невидимый»)"), gb);
	_cbGhostActive->setFont(Theme::uiFont(8, true));
	_cbSendReadMsg = new QCheckBox(QStringLiteral("Не отправлять статус прочтения сообщений"), gb);
	_cbSendReadStories = new QCheckBox(QStringLiteral("Не отправлять статус просмотра историй"), gb);
	_cbSendOnline = new QCheckBox(QStringLiteral("Не отправлять пакеты «В сети» (Online)"), gb);
	_cbSendTyping = new QCheckBox(QStringLiteral("Не отправлять статус «печатает...» / загрузки файлов"), gb);
	_cbSendOfflineAfter = new QCheckBox(QStringLiteral("Отправлять «Оффлайн» сразу после вынужденного онлайна"), gb);
	_cbMarkReadAfterAction = new QCheckBox(QStringLiteral("Отмечать чат прочитанным после отправки ответа"), gb);
	_cbUseScheduled = new QCheckBox(QStringLiteral("Отправлять отложенными сообщениями в Ghost Mode"), gb);
	_cbSilentInGhost = new QCheckBox(QStringLiteral("Отправлять без звука в Ghost Mode"), gb);

	l->addWidget(_cbGhostActive);
	l->addWidget(_cbSendReadMsg);
	l->addWidget(_cbSendReadStories);
	l->addWidget(_cbSendOnline);
	l->addWidget(_cbSendTyping);
	l->addWidget(_cbSendOfflineAfter);
	l->addWidget(_cbMarkReadAfterAction);
	l->addWidget(_cbUseScheduled);
	l->addWidget(_cbSilentInGhost);

	lay->addWidget(gb);
	lay->addStretch(1);
	return w;
}

QWidget *PreferencesDialog::buildAyuHistoryPage() {
	auto *w = new QWidget(this);
	auto *lay = new QVBoxLayout(w);
	lay->setContentsMargins(0, 0, 0, 0);
	lay->setSpacing(8);

	auto *gbSave = new QGroupBox(QStringLiteral("Сохранение удалённых и изменённых сообщений"), w);
	auto *form = new QFormLayout(gbSave);
	form->setSpacing(5);
	_cbSaveDeleted = new QCheckBox(QStringLiteral("Сохранять удалённые сообщения (Anti-Recall)"), gbSave);
	_cbSaveHistory = new QCheckBox(QStringLiteral("Сохранять историю редактирования сообщений"), gbSave);
	_cbSaveForBots = new QCheckBox(QStringLiteral("Сохранять историю для ботов"), gbSave);
	_cbSemiTransDeleted = new QCheckBox(QStringLiteral("Отображать удалённые сообщения приглушённо и зачёркнуто"), gbSave);
	_edDeletedMark = new QLineEdit(gbSave);
	_edEditedMark = new QLineEdit(gbSave);

	form->addRow(_cbSaveDeleted);
	form->addRow(_cbSaveHistory);
	form->addRow(_cbSaveForBots);
	form->addRow(_cbSemiTransDeleted);
	form->addRow(QStringLiteral("Метка удалённого:"), _edDeletedMark);
	form->addRow(QStringLiteral("Метка изменённого:"), _edEditedMark);
	lay->addWidget(gbSave);

	auto *gbProt = new QGroupBox(QStringLiteral("Фильтры и приватность"), w);
	auto *lp = new QVBoxLayout(gbProt);
	lp->setSpacing(5);
	_cbFiltersEnabled = new QCheckBox(QStringLiteral("Включить локальные фильтры сообщений (Regex)"), gbProt);
	_cbHideBlocked = new QCheckBox(QStringLiteral("Скрывать сообщения от заблокированных пользователей"), gbProt);
	_cbStreamerMode = new QCheckBox(QStringLiteral("Режим стримера (защита окон от захвата экрана)"), gbProt);
	_cbGhostInTray = new QCheckBox(QStringLiteral("Показывать переключатель Ghost Mode в меню трея"), gbProt);
	lp->addWidget(_cbFiltersEnabled);
	lp->addWidget(_cbHideBlocked);
	lp->addWidget(_cbStreamerMode);
	lp->addWidget(_cbGhostInTray);
	lay->addWidget(gbProt);
	lay->addStretch(1);
	return w;
}

QWidget *PreferencesDialog::buildAppearancePage() {
	auto *w = new QWidget(this);
	auto *lay = new QVBoxLayout(w);
	lay->setContentsMargins(0, 0, 0, 0);

	auto *gb = new QGroupBox(QStringLiteral("Скин QIP 2005 и оформление"), w);
	auto *form = new QFormLayout(gb);
	form->setSpacing(7);

	auto *skinRow = new QHBoxLayout();
	_edSkinPath = new QLineEdit(gb);
	_edSkinPath->setPlaceholderText(QStringLiteral("Встроенный скин / путь к папке skin_qip2005"));
	skinRow->addWidget(_edSkinPath, 1);
	auto *btnBrowse = new QipActionButton(QStringLiteral("..."), gb);
	btnBrowse->setFixedWidth(28);
	connect(btnBrowse, &QPushButton::clicked, this, [this] {
		const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Выбрать папку скина QIP 2005"));
		if (!dir.isEmpty()) _edSkinPath->setText(dir);
	});
	skinRow->addWidget(btnBrowse);
	form->addRow(QStringLiteral("Папка скина:"), skinRow);

	_spnFontSize = new QSpinBox(gb);
	_spnFontSize->setRange(7, 14);
	_spnFontSize->setSuffix(QStringLiteral(" pt"));
	form->addRow(QStringLiteral("Размер шрифта списка:"), _spnFontSize);

	_cbForceLightTitle = new QCheckBox(QStringLiteral("Принудительно светлая рамка окна Windows 10/11"), gb);
	_cbShowReactions = new QCheckBox(QStringLiteral("Показывать реакции под сообщениями в чате"), gb);
	form->addRow(_cbForceLightTitle);
	form->addRow(_cbShowReactions);

	lay->addWidget(gb);
	lay->addStretch(1);
	return w;
}

QWidget *PreferencesDialog::buildConnectionPage() {
	auto *w = new QWidget(this);
	auto *lay = new QVBoxLayout(w);
	lay->setContentsMargins(0, 0, 0, 0);

	auto *gb = new QGroupBox(QStringLiteral("Настройки прокси-сервера Telegram"), w);
	auto *form = new QFormLayout(gb);
	form->setSpacing(7);

	_cmbProxyType = new QComboBox(gb);
	_cmbProxyType->addItems({
		QStringLiteral("Без прокси (прямое подключение)"),
		QStringLiteral("SOCKS5"),
		QStringLiteral("HTTP"),
		QStringLiteral("MTProto"),
	});
	_edProxyHost = new QLineEdit(gb);
	_edProxyHost->setPlaceholderText(QStringLiteral("127.0.0.1"));
	_spnProxyPort = new QSpinBox(gb);
	_spnProxyPort->setRange(1, 65535);
	_edProxyUser = new QLineEdit(gb);
	_edProxyUser->setPlaceholderText(QStringLiteral("Логин или MTProto secret (опционально)"));

	form->addRow(QStringLiteral("Тип подключения:"), _cmbProxyType);
	form->addRow(QStringLiteral("Сервер:"), _edProxyHost);
	form->addRow(QStringLiteral("Порт:"), _spnProxyPort);
	form->addRow(QStringLiteral("Логин / Secret:"), _edProxyUser);

	lay->addWidget(gb);
	lay->addStretch(1);
	return w;
}

void PreferencesDialog::selectSection(int index) {
	if (index >= 0 && index < _nav->count()) {
		_nav->setCurrentRow(index);
	}
}

void PreferencesDialog::loadFromSnapshot(const SettingsSnapshot &s) {
	_cbAutostart->setChecked(s.autostart);
	_cbShowTray->setChecked(s.showTrayIcon);
	_cbHideNative->setChecked(s.hideNativeHost);
	_cbDisableAds->setChecked(s.disableAds);
	_cbDisableStories->setChecked(s.disableStories);
	_cbDisableLinkWarn->setChecked(s.disableOpenLinkWarning);
	_cbAutoCheckUpdates->setChecked(s.autoCheckUpdates);

	_cbShowOffline->setChecked(s.showOfflineContacts);
	_cbShowGroups->setChecked(s.showGroups);
	_cbShowCounters->setChecked(s.showOnlineCounters);
	_cbSortRecent->setChecked(s.sortByRecent);

	_cmbChatMode->setCurrentIndex(s.defaultChatMode == ChatWindowMode::Separate ? 1 : 0);
	_cbCompactMode->setChecked(s.compactMode);
	_cbSendOnEnter->setChecked(!s.sendOnEnter);
	_cbShowSeconds->setChecked(s.showSeconds);
	_cbSimpleQuotes->setChecked(s.simpleQuotes);
	_cbConvertSmiliesOnSend->setChecked(s.convertSmiliesToEmojiOnSend);
	_cbRenderEmojiAsKolobok->setChecked(s.renderEmojiAsKoloboks);

	_cbShowPopups->setChecked(s.showPopups);
	_spnPopupSec->setValue(s.popupDurationSec);
	_cbPlaySounds->setChecked(s.playSounds);
	_cbSoundIncoming->setChecked(s.soundIncoming);
	_rbIncomingUhOh->setChecked(s.soundUseUhOh);
	_rbIncomingQip->setChecked(!s.soundUseUhOh);
	_cbSoundOutgoing->setChecked(s.soundOutgoing);
	_cbSoundOnline->setChecked(s.soundOnline);
	_cbSoundStartup->setChecked(s.soundStartup);
	_cbNoNotifyDelay->setChecked(s.disableNotificationsDelay);
	_cbFlashUnread->setChecked(s.flashUnread);

	_cbGhostActive->setChecked(s.ghostModeActive);
	_cbSendReadMsg->setChecked(!s.sendReadMessages);
	_cbSendReadStories->setChecked(!s.sendReadStories);
	_cbSendOnline->setChecked(!s.sendOnlinePackets);
	_cbSendTyping->setChecked(!s.sendUploadProgress);
	_cbSendOfflineAfter->setChecked(s.sendOfflineAfterOnline);
	_cbMarkReadAfterAction->setChecked(s.markReadAfterAction);
	_cbUseScheduled->setChecked(s.useScheduledMessages);
	_cbSilentInGhost->setChecked(s.sendWithoutSoundInGhost);

	_cbSaveDeleted->setChecked(s.saveDeletedMessages);
	_cbSaveHistory->setChecked(s.saveMessagesHistory);
	_cbSaveForBots->setChecked(s.saveForBots);
	_cbSemiTransDeleted->setChecked(s.semiTransparentDeleted);
	_edDeletedMark->setText(s.deletedMark);
	_edEditedMark->setText(s.editedMark);
	_cbFiltersEnabled->setChecked(s.filtersEnabled);
	_cbHideBlocked->setChecked(s.hideFromBlocked);
	_cbStreamerMode->setChecked(s.streamerMode);
	_cbGhostInTray->setChecked(s.showGhostToggleInTray);

	_edSkinPath->setText(s.skinPath);
	_spnFontSize->setValue(s.contactFontSize);
	_cbForceLightTitle->setChecked(s.forceLightTitleBar);
	_cbShowReactions->setChecked(s.showReactions);

	_cmbProxyType->setCurrentIndex(qBound(0, s.proxyType, 3));
	_edProxyHost->setText(s.proxyHost);
	_spnProxyPort->setValue(s.proxyPort);
	_edProxyUser->setText(s.proxyUser);
}

SettingsSnapshot PreferencesDialog::snapshot() const {
	SettingsSnapshot s;
	s.autostart = _cbAutostart->isChecked();
	s.showTrayIcon = _cbShowTray->isChecked();
	s.hideNativeHost = _cbHideNative->isChecked();
	s.disableAds = _cbDisableAds->isChecked();
	s.disableStories = _cbDisableStories->isChecked();
	s.disableOpenLinkWarning = _cbDisableLinkWarn->isChecked();
	s.autoCheckUpdates = _cbAutoCheckUpdates->isChecked();

	s.showOfflineContacts = _cbShowOffline->isChecked();
	s.showGroups = _cbShowGroups->isChecked();
	s.showOnlineCounters = _cbShowCounters->isChecked();
	s.sortByRecent = _cbSortRecent->isChecked();

	s.defaultChatMode = (_cmbChatMode->currentIndex() == 1) ? ChatWindowMode::Separate : ChatWindowMode::Tabbed;
	s.compactMode = _cbCompactMode->isChecked();
	s.sendOnEnter = !_cbSendOnEnter->isChecked();
	s.showSeconds = _cbShowSeconds->isChecked();
	s.simpleQuotes = _cbSimpleQuotes->isChecked();
	s.convertSmiliesToEmojiOnSend = _cbConvertSmiliesOnSend->isChecked();
	s.renderEmojiAsKoloboks = _cbRenderEmojiAsKolobok->isChecked();

	s.showPopups = _cbShowPopups->isChecked();
	s.popupDurationSec = _spnPopupSec->value();
	s.playSounds = _cbPlaySounds->isChecked();
	s.soundIncoming = _cbSoundIncoming->isChecked();
	s.soundUseUhOh = _rbIncomingUhOh->isChecked();
	s.soundOutgoing = _cbSoundOutgoing->isChecked();
	s.soundOnline = _cbSoundOnline->isChecked();
	s.soundStartup = _cbSoundStartup->isChecked();
	s.disableNotificationsDelay = _cbNoNotifyDelay->isChecked();
	s.flashUnread = _cbFlashUnread->isChecked();

	s.ghostModeActive = _cbGhostActive->isChecked();
	s.sendReadMessages = !_cbSendReadMsg->isChecked();
	s.sendReadStories = !_cbSendReadStories->isChecked();
	s.sendOnlinePackets = !_cbSendOnline->isChecked();
	s.sendUploadProgress = !_cbSendTyping->isChecked();
	s.sendOfflineAfterOnline = _cbSendOfflineAfter->isChecked();
	s.markReadAfterAction = _cbMarkReadAfterAction->isChecked();
	s.useScheduledMessages = _cbUseScheduled->isChecked();
	s.sendWithoutSoundInGhost = _cbSilentInGhost->isChecked();

	s.saveDeletedMessages = _cbSaveDeleted->isChecked();
	s.saveMessagesHistory = _cbSaveHistory->isChecked();
	s.saveForBots = _cbSaveForBots->isChecked();
	s.semiTransparentDeleted = _cbSemiTransDeleted->isChecked();
	s.deletedMark = _edDeletedMark->text();
	s.editedMark = _edEditedMark->text();
	s.filtersEnabled = _cbFiltersEnabled->isChecked();
	s.hideFromBlocked = _cbHideBlocked->isChecked();
	s.streamerMode = _cbStreamerMode->isChecked();
	s.showGhostToggleInTray = _cbGhostInTray->isChecked();

	s.skinPath = _edSkinPath->text();
	s.contactFontSize = _spnFontSize->value();
	s.forceLightTitleBar = _cbForceLightTitle->isChecked();
	s.showReactions = _cbShowReactions->isChecked();

	s.proxyType = _cmbProxyType->currentIndex();
	s.proxyHost = _edProxyHost->text().trimmed();
	s.proxyPort = _spnProxyPort->value();
	s.proxyUser = _edProxyUser->text();
	return s;
}

} // namespace Nostalgy
