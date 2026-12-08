#include "2kgram/ui/preferences_dialog.h"

#include "2kgram/model/shell_backend.h"
#include "2kgram/model/version.h"
#include "2kgram/ui/proxy_confirm_dialog.h"
#include "2kgram/ui/theme.h"
#include "2kgram/ui/widgets.h"

#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDoubleSpinBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QFrame>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QRadioButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QVBoxLayout>

namespace Gram2k {
namespace {

QComboBox *makePrivacyCombo(QWidget *parent) {
	auto *c = new QComboBox(parent);
	c->addItem(QStringLiteral("Все"), static_cast<int>(PrivacyLevel::Everyone));
	c->addItem(QStringLiteral("Мои контакты"), static_cast<int>(PrivacyLevel::Contacts));
	c->addItem(QStringLiteral("Никто"), static_cast<int>(PrivacyLevel::Nobody));
	return c;
}

QComboBox *makeCtxVisibilityCombo(QWidget *parent) {
	auto *c = new QComboBox(parent);
	c->addItem(QStringLiteral("Скрыто"), 0);
	c->addItem(QStringLiteral("Всегда"), 1);
	c->addItem(QStringLiteral("С Shift"), 2);
	return c;
}

void setComboByData(QComboBox *c, const QVariant &data, int fallbackIdx = 0) {
	if (!c) return;
	const int idx = c->findData(data);
	c->setCurrentIndex(idx >= 0 ? idx : qBound(0, fallbackIdx, qMax(0, c->count() - 1)));
}

} // namespace

PreferencesDialog::PreferencesDialog(
	const SettingsSnapshot &initial,
	IShellBackend *backend,
	QWidget *parent)
: QDialog(parent)
, _initial(initial)
, _backend(backend) {
	setupUi();
	bindBackend();
	loadFromSnapshot(_initial);
	refreshDynamicLists();
}

QWidget *PreferencesDialog::wrapScrollable(QWidget *inner) {
	auto *sa = new QScrollArea(this);
	sa->setWidgetResizable(true);
	sa->setFrameShape(QFrame::NoFrame);
	sa->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	sa->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; }"));
	inner->setStyleSheet(QStringLiteral("QWidget#ScrollInner { background: #F4F4F4; }"));
	inner->setObjectName(QStringLiteral("ScrollInner"));
	sa->setWidget(inner);
	return sa;
}

void PreferencesDialog::setupUi() {
	setWindowTitle(QStringLiteral("Настройки 2kGram"));
	setWindowIcon(Theme::icon(Theme::IconId::Preferences));
	resize(764, 530);
	setMinimumSize(700, 470);
	setFont(Theme::uiFont(8, false));
	Theme::forceLightTitleBar(this);

	setStyleSheet(QStringLiteral(
		"QDialog { background: #F0F0F0; color: #000000; }"
		"QListWidget { background: #FFFFFF; color: #000000; border: 1px solid #A0A0A0; font-family: 'Tahoma'; font-size: 8pt; }"
		"QListWidget::item { height: 24px; padding-left: 4px; }"
		"QListWidget::item:selected { background: #C8E2FC; color: #000000; border: 1px solid #357EC9; }"
		"QTabWidget::pane { background: #F4F4F4; border: 1px solid #B0B0B0; top: -1px; }"
		"QTabBar::tab { background: #E4E4E4; color: #202020; border: 1px solid #B0B0B0; padding: 4px 9px; margin-right: 2px; font-family: 'Tahoma'; font-size: 8pt; }"
		"QTabBar::tab:selected { background: #F4F4F4; color: #000000; font-weight: bold; border-bottom-color: #F4F4F4; }"
		"QGroupBox { color: #000000; font-weight: bold; border: 1px solid #C8C8C8; margin-top: 8px; padding-top: 6px; }"
		"QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }"
		"QCheckBox, QRadioButton, QLabel { color: #000000; font-weight: normal; font-family: 'Tahoma'; font-size: 8pt; }"
		"QLineEdit, QPlainTextEdit, QSpinBox, QDoubleSpinBox, QComboBox { background: #FFFFFF; color: #000000; border: 1px solid #A0A0A0; padding: 2px 4px; font-family: 'Tahoma'; font-size: 8pt; }"
	));

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(8, 8, 8, 8);
	root->setSpacing(6);

	auto *body = new QHBoxLayout();
	body->setSpacing(8);

	// Left navigation list
	_nav = new QListWidget(this);
	_nav->setFixedWidth(206);
	_nav->setIconSize(QSize(16, 16));
	_nav->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

	struct SectionSpec {
		Theme::IconId icon;
		QString title;
		bool accent = false;
	};
	const QVector<SectionSpec> sections = {
		{ Theme::IconId::UserInfo, QStringLiteral("Мой аккаунт"), false },
		{ Theme::IconId::IncomingMessage, QStringLiteral("Уведомления"), false },
		{ Theme::IconId::PrivacyList, QStringLiteral("Конфиденциальность"), false },
		{ Theme::IconId::SendBtn, QStringLiteral("Чаты и медиа"), false },
		{ Theme::IconId::GroupsToggle, QStringLiteral("Папки с чатами"), false },
		{ Theme::IconId::CompactToggle, QStringLiteral("Устройства"), false },
		{ Theme::IconId::SoundToggle, QStringLiteral("Звонки и звук"), false },
		{ Theme::IconId::Preferences, QStringLiteral("Продвинутые"), false },
		{ Theme::IconId::StatusInvisible, QStringLiteral("AyuGram Preferences"), true },
		{ Theme::IconId::AppLogo, QStringLiteral("2kGram Preferences"), true },
	};
	for (const auto &sec : sections) {
		auto *it = new QListWidgetItem(Theme::icon(sec.icon), sec.title);
		if (sec.accent) {
			QFont f = Theme::uiFont(8, true);
			it->setFont(f);
		}
		_nav->addItem(it);
	}
	body->addWidget(_nav);

	// Right column
	auto *rightCol = new QVBoxLayout();
	rightCol->setSpacing(6);

	_sectionHeader = new QLabel(QStringLiteral("Мой аккаунт"), this);
	_sectionHeader->setFixedHeight(24);
	_sectionHeader->setAlignment(Qt::AlignCenter);
	_sectionHeader->setFont(Theme::uiFont(9, true));
	_sectionHeader->setStyleSheet(QStringLiteral(
		"QLabel { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #FBFBFB, stop:1 #EAEAEA); "
		"color: #202020; border: 1px solid #B0B0B0; }"
	));
	rightCol->addWidget(_sectionHeader);

	auto *pageFrame = new QFrame(this);
	pageFrame->setObjectName(QStringLiteral("PageFrame"));
	pageFrame->setStyleSheet(QStringLiteral("QFrame#PageFrame { background: #F4F4F4; border: 1px solid #B0B0B0; }"));
	auto *frameLay = new QVBoxLayout(pageFrame);
	frameLay->setContentsMargins(6, 6, 6, 6);

	_pages = new QStackedWidget(pageFrame);
	_pages->addWidget(wrapScrollable(buildAccountPage()));
	_pages->addWidget(wrapScrollable(buildNotificationsPage()));
	_pages->addWidget(buildPrivacyPage());
	_pages->addWidget(buildChatsMediaPage());
	_pages->addWidget(wrapScrollable(buildFoldersPage()));
	_pages->addWidget(wrapScrollable(buildDevicesPage()));
	_pages->addWidget(wrapScrollable(buildCallsPage()));
	_pages->addWidget(buildAdvancedPage());
	_pages->addWidget(buildAyuGramPage());
	_pages->addWidget(buildGram2kPage());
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
	_nav->setCurrentRow(SecGram2k);

	// Feedback status bar
	_feedbackLabel = new QLabel(this);
	_feedbackLabel->setVisible(false);
	_feedbackLabel->setWordWrap(true);
	root->addWidget(_feedbackLabel);

	// Bottom bar (always keeps "Все настройки Telegram..." fallback)
	auto *foot = new QHBoxLayout();
	foot->setSpacing(6);

	auto *btnDefaults = new QipActionButton(QStringLiteral("По умолчанию"), this);
	btnDefaults->setFixedWidth(104);
	connect(btnDefaults, &QPushButton::clicked, this, [this] { loadFromSnapshot(SettingsSnapshot{}); });
	foot->addWidget(btnDefaults);

	auto *btnNative = new QipActionButton(QStringLiteral("Все настройки Telegram..."), this);
	btnNative->setFixedWidth(164);
	btnNative->setToolTip(QStringLiteral("Вернуться к стандартному интерфейсу Telegram / AyuGram"));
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
		showFeedbackBanner(true, QStringLiteral("Настройки применены и сохранены."));
	});
	foot->addWidget(btnApply);

	root->addLayout(foot);
}

void PreferencesDialog::bindBackend() {
	if (!_backend) return;

	connect(_backend, &IShellBackend::settingsFeedback, this, &PreferencesDialog::showFeedbackBanner);
	connect(_backend, &IShellBackend::privacyAndSecurityLoaded, this, &PreferencesDialog::populatePrivacyUi);
	connect(_backend, &IShellBackend::blockedPeersLoaded, this, &PreferencesDialog::refreshBlockedList);
	connect(_backend, &IShellBackend::activeSessionsLoaded, this, &PreferencesDialog::refreshSessionsList);
	connect(_backend, &IShellBackend::chatFoldersChanged, this, &PreferencesDialog::refreshFoldersList);
	connect(_backend, &IShellBackend::proxyServersChanged, this, &PreferencesDialog::refreshProxyList);
	connect(_backend, &IShellBackend::ayuRegexFiltersChanged, this, &PreferencesDialog::refreshRegexFiltersList);
	connect(_backend, &IShellBackend::localCacheSizeChanged, this, [this](const QString &sz) {
		if (_lblCacheSize) _lblCacheSize->setText(QStringLiteral("Текущий размер кэша: <b>%1</b>").arg(sz.toHtmlEscaped()));
	});

	_backend->requestPrivacyAndSecurity();
	_backend->requestActiveSessions();
}

void PreferencesDialog::showFeedbackBanner(bool ok, const QString &text) {
	if (!_feedbackLabel) return;
	_feedbackLabel->setVisible(!text.isEmpty());
	_feedbackLabel->setText(text);
	_feedbackLabel->setStyleSheet(ok
		? QStringLiteral("QLabel { color: #1B5E20; background: #E8F5E9; border: 1px solid #A5D6A7; padding: 3px 6px; }")
		: QStringLiteral("QLabel { color: #B71C1C; background: #FFEBEE; border: 1px solid #EF9A9A; padding: 3px 6px; }"));
}

void PreferencesDialog::refreshDynamicLists() {
	if (_backend) {
		const auto prof = _backend->selfProfile();
		if (_edFirstName) _edFirstName->setText(prof.firstName);
		if (_edLastName) _edLastName->setText(prof.lastName);
		if (_edUsername) _edUsername->setText(prof.username);
		if (_edBio) _edBio->setPlainText(prof.bio);
		if (_lblPhone) _lblPhone->setText(prof.phone.isEmpty() ? QStringLiteral("Скрыт / не указан") : prof.phone);
		if (_lblCacheSize) {
			_lblCacheSize->setText(QStringLiteral("Текущий размер кэша: <b>%1</b>").arg(_backend->localCacheSizeText().toHtmlEscaped()));
		}

		auto fillDevices = [&](QComboBox *cmb, int kind, const QString &curId) {
			if (!cmb) return;
			cmb->clear();
			for (const auto &d : _backend->mediaDevices(kind)) {
				cmb->addItem(d.name, d.id);
			}
			setComboByData(cmb, curId, 0);
		};
		fillDevices(_cmbPlaybackDev, 0, _initial.tgPlaybackDeviceId);
		fillDevices(_cmbCaptureDev, 1, _initial.tgCaptureDeviceId);
		fillDevices(_cmbCameraDev, 2, _initial.tgCameraDeviceId);
	}
	refreshFoldersList();
	refreshProxyList();
	refreshRegexFiltersList();
}

// ===== 0. Account =====
QWidget *PreferencesDialog::buildAccountPage() {
	auto *w = new QWidget(this);
	auto *lay = new QVBoxLayout(w);
	lay->setContentsMargins(4, 4, 4, 4);
	lay->setSpacing(8);

	auto *gbProf = new QGroupBox(QStringLiteral("Профиль Telegram"), w);
	auto *form = new QFormLayout(gbProf);
	form->setSpacing(6);

	_edFirstName = new QLineEdit(gbProf);
	_edLastName = new QLineEdit(gbProf);
	_edUsername = new QLineEdit(gbProf);
	_edUsername->setPlaceholderText(QStringLiteral("username (без @)"));
	_edBio = new QPlainTextEdit(gbProf);
	_edBio->setFixedHeight(58);
	_lblPhone = new QLabel(QStringLiteral("—"), gbProf);

	form->addRow(QStringLiteral("Имя:"), _edFirstName);
	form->addRow(QStringLiteral("Фамилия:"), _edLastName);
	form->addRow(QStringLiteral("Имя пользователя (@):"), _edUsername);
	form->addRow(QStringLiteral("О себе (Bio):"), _edBio);
	form->addRow(QStringLiteral("Номер телефона:"), _lblPhone);

	auto *btnRow = new QHBoxLayout();
	auto *btnSaveProf = new QipActionButton(QStringLiteral("Сохранить профиль в Telegram"), gbProf);
	connect(btnSaveProf, &QPushButton::clicked, this, [this] {
		if (_backend) {
			_backend->updateSelfProfile(
				_edFirstName->text(),
				_edLastName->text(),
				_edBio->toPlainText(),
				_edUsername->text());
		}
	});
	btnRow->addWidget(btnSaveProf);

	auto *btnAvatar = new QipActionButton(QStringLiteral("Сменить аватар..."), gbProf);
	connect(btnAvatar, &QPushButton::clicked, this, [this] {
		const QString path = QFileDialog::getOpenFileName(
			this,
			QStringLiteral("Выберите фото профиля"),
			QString(),
			QStringLiteral("Изображения (*.png *.jpg *.jpeg *.webp *.bmp)"));
		if (!path.isEmpty() && _backend) {
			_backend->updateSelfAvatar(path);
		}
	});
	btnRow->addWidget(btnAvatar);
	btnRow->addStretch(1);
	form->addRow(QString(), btnRow);
	lay->addWidget(gbProf);

	auto *gbAcc = new QGroupBox(QStringLiteral("Управление аккаунтом"), w);
	auto *accLay = new QHBoxLayout(gbAcc);
	auto *btnLogout = new QipActionButton(QStringLiteral("Выйти из аккаунта Telegram..."), gbAcc);
	connect(btnLogout, &QPushButton::clicked, this, [this] {
		const auto res = QMessageBox::question(
			this,
			QStringLiteral("Выход из аккаунта"),
			QStringLiteral("Вы действительно хотите выйти из текущего аккаунта Telegram?"));
		if (res == QMessageBox::Yes && _backend) {
			_backend->logOutAccount();
		}
	});
	accLay->addWidget(btnLogout);
	accLay->addStretch(1);
	lay->addWidget(gbAcc);
	lay->addStretch(1);
	return w;
}

// ===== 1. Telegram Notifications =====
QWidget *PreferencesDialog::buildNotificationsPage() {
	auto *w = new QWidget(this);
	auto *lay = new QVBoxLayout(w);
	lay->setContentsMargins(4, 4, 4, 4);
	lay->setSpacing(8);

	auto *gbGlobal = new QGroupBox(QStringLiteral("Глобальные уведомления Telegram (облако)"), w);
	auto *l1 = new QVBoxLayout(gbGlobal);
	l1->setSpacing(5);
	_cbTgNotifyPrivate = new QCheckBox(QStringLiteral("Уведомления из личных чатов"), gbGlobal);
	_cbTgNotifyGroups = new QCheckBox(QStringLiteral("Уведомления из групп"), gbGlobal);
	_cbTgNotifyChannels = new QCheckBox(QStringLiteral("Уведомления из каналов"), gbGlobal);
	_cbTgNotifyPinned = new QCheckBox(QStringLiteral("Уведомлять о закреплённых сообщениях"), gbGlobal);
	l1->addWidget(_cbTgNotifyPrivate);
	l1->addWidget(_cbTgNotifyGroups);
	l1->addWidget(_cbTgNotifyChannels);
	l1->addWidget(_cbTgNotifyPinned);
	lay->addWidget(gbGlobal);

	auto *gbSys = new QGroupBox(QStringLiteral("Системные уведомления и счётчики (ядро Telegram)"), w);
	auto *l2 = new QVBoxLayout(gbSys);
	l2->setSpacing(5);
	_cbTgDesktopNotify = new QCheckBox(QStringLiteral("Показывать системные уведомления Windows (в дополнение к QIP-тостам)"), gbSys);
	_cbTgSoundNotify = new QCheckBox(QStringLiteral("Воспроизводить стандартные звуки Telegram (если отключены звуки QIP)"), gbSys);
	_cbTgFlashBounce = new QCheckBox(QStringLiteral("Мигать иконкой в панели задач при новых сообщениях"), gbSys);
	_cbTgIncludeMuted = new QCheckBox(QStringLiteral("Учитывать заглушённые чаты в счётчике непрочитанных"), gbSys);
	_cbTgIncludeMutedFolders = new QCheckBox(QStringLiteral("Учитывать заглушённые чаты на вкладках папок"), gbSys);
	_cbTgCountMessages = new QCheckBox(QStringLiteral("Считать количество сообщений вместо количества чатов"), gbSys);

	auto *viewRow = new QHBoxLayout();
	viewRow->addWidget(new QLabel(QStringLiteral("Содержимое уведомления:"), gbSys));
	_cmbTgNotifyView = new QComboBox(gbSys);
	_cmbTgNotifyView->addItem(QStringLiteral("Имя отправителя и текст"), 0);
	_cmbTgNotifyView->addItem(QStringLiteral("Только имя отправителя"), 1);
	_cmbTgNotifyView->addItem(QStringLiteral("Скрыть имя и текст"), 2);
	viewRow->addWidget(_cmbTgNotifyView);
	viewRow->addStretch(1);

	l2->addWidget(_cbTgDesktopNotify);
	l2->addWidget(_cbTgSoundNotify);
	l2->addWidget(_cbTgFlashBounce);
	l2->addLayout(viewRow);
	l2->addWidget(_cbTgIncludeMuted);
	l2->addWidget(_cbTgIncludeMutedFolders);
	l2->addWidget(_cbTgCountMessages);
	lay->addWidget(gbSys);

	auto *hint = new QLabel(
		QStringLiteral("Звуки QIP 2010 / ICQ («Uh-oh!») и классические всплывающие тосты QIP настраиваются в разделе «2kGram Preferences»."),
		w);
	hint->setWordWrap(true);
	hint->setStyleSheet(QStringLiteral("QLabel { color: #505050; }"));
	lay->addWidget(hint);
	lay->addStretch(1);
	return w;
}

// ===== 2. Privacy & Security =====
QWidget *PreferencesDialog::buildPrivacyPage() {
	_tabsPrivacy = new QTabWidget(this);

	// Subtab 0: Cloud Privacy
	auto *tPriv = new QWidget(this);
	auto *pLay = new QVBoxLayout(tPriv);
	pLay->setContentsMargins(6, 6, 6, 6);
	pLay->setSpacing(6);

	auto *gbRules = new QGroupBox(QStringLiteral("Кто видит мои данные (облако Telegram)"), tPriv);
	auto *grid = new QGridLayout(gbRules);
	grid->setHorizontalSpacing(10);
	grid->setVerticalSpacing(5);

	_cmbPrivPhone = makePrivacyCombo(gbRules);
	_cmbPrivLastSeen = makePrivacyCombo(gbRules);
	_cmbPrivPhoto = makePrivacyCombo(gbRules);
	_cmbPrivForwards = makePrivacyCombo(gbRules);
	_cmbPrivCalls = makePrivacyCombo(gbRules);
	_cmbPrivCallsP2P = makePrivacyCombo(gbRules);
	_cmbPrivInvites = makePrivacyCombo(gbRules);
	_cmbPrivVoices = makePrivacyCombo(gbRules);
	_cmbPrivAbout = makePrivacyCombo(gbRules);
	_cmbPrivBirthday = makePrivacyCombo(gbRules);

	grid->addWidget(new QLabel(QStringLiteral("Номер телефона:"), gbRules), 0, 0);
	grid->addWidget(_cmbPrivPhone, 0, 1);
	grid->addWidget(new QLabel(QStringLiteral("Последняя активность:"), gbRules), 0, 2);
	grid->addWidget(_cmbPrivLastSeen, 0, 3);

	grid->addWidget(new QLabel(QStringLiteral("Фото профиля:"), gbRules), 1, 0);
	grid->addWidget(_cmbPrivPhoto, 1, 1);
	grid->addWidget(new QLabel(QStringLiteral("Пересылка сообщений:"), gbRules), 1, 2);
	grid->addWidget(_cmbPrivForwards, 1, 3);

	grid->addWidget(new QLabel(QStringLiteral("Звонки:"), gbRules), 2, 0);
	grid->addWidget(_cmbPrivCalls, 2, 1);
	grid->addWidget(new QLabel(QStringLiteral("Звонки Peer-to-Peer:"), gbRules), 2, 2);
	grid->addWidget(_cmbPrivCallsP2P, 2, 3);

	grid->addWidget(new QLabel(QStringLiteral("Приглашения в группы:"), gbRules), 3, 0);
	grid->addWidget(_cmbPrivInvites, 3, 1);
	grid->addWidget(new QLabel(QStringLiteral("Голосовые (Premium):"), gbRules), 3, 2);
	grid->addWidget(_cmbPrivVoices, 3, 3);

	grid->addWidget(new QLabel(QStringLiteral("О себе (Bio):"), gbRules), 4, 0);
	grid->addWidget(_cmbPrivAbout, 4, 1);
	grid->addWidget(new QLabel(QStringLiteral("День рождения:"), gbRules), 4, 2);
	grid->addWidget(_cmbPrivBirthday, 4, 3);
	pLay->addWidget(gbRules);

	auto *gbExtra = new QGroupBox(QStringLiteral("Дополнительная приватность"), tPriv);
	auto *el = new QVBoxLayout(gbExtra);
	el->setSpacing(4);
	_cbPrivArchiveNew = new QCheckBox(QStringLiteral("Архивировать и выключать уведомления для новых чатов от незнакомцев"), gbExtra);
	_cbPrivHideReadTime = new QCheckBox(QStringLiteral("Скрывать время прочтения сообщений"), gbExtra);
	_cbPrivSensitive = new QCheckBox(QStringLiteral("Выключить фильтрацию деликатного контента (18+)"), gbExtra);
	el->addWidget(_cbPrivArchiveNew);
	el->addWidget(_cbPrivHideReadTime);
	el->addWidget(_cbPrivSensitive);

	auto *savePrivRow = new QHBoxLayout();
	auto *btnSavePriv = new QipActionButton(QStringLiteral("Сохранить приватность в Telegram"), gbExtra);
	connect(btnSavePriv, &QPushButton::clicked, this, [this] {
		if (!_backend) return;
		PrivacyRulesSnapshot r;
		r.phoneNumber = static_cast<PrivacyLevel>(_cmbPrivPhone->currentData().toInt());
		r.lastSeen = static_cast<PrivacyLevel>(_cmbPrivLastSeen->currentData().toInt());
		r.profilePhoto = static_cast<PrivacyLevel>(_cmbPrivPhoto->currentData().toInt());
		r.forwards = static_cast<PrivacyLevel>(_cmbPrivForwards->currentData().toInt());
		r.calls = static_cast<PrivacyLevel>(_cmbPrivCalls->currentData().toInt());
		r.callsP2P = static_cast<PrivacyLevel>(_cmbPrivCallsP2P->currentData().toInt());
		r.invites = static_cast<PrivacyLevel>(_cmbPrivInvites->currentData().toInt());
		r.voices = static_cast<PrivacyLevel>(_cmbPrivVoices->currentData().toInt());
		r.about = static_cast<PrivacyLevel>(_cmbPrivAbout->currentData().toInt());
		r.birthday = static_cast<PrivacyLevel>(_cmbPrivBirthday->currentData().toInt());
		r.archiveAndMuteNew = _cbPrivArchiveNew->isChecked();
		r.hideReadTime = _cbPrivHideReadTime->isChecked();
		r.disableSensitiveContent = _cbPrivSensitive->isChecked();
		r.defaultHistoryTtlSec = _cmbDefaultHistoryTtl->currentData().toInt();
		r.accountTtlDays = _cmbAccountTtl->currentData().toInt();
		_backend->savePrivacyRules(r);
	});
	savePrivRow->addWidget(btnSavePriv);
	savePrivRow->addStretch(1);
	el->addLayout(savePrivRow);
	pLay->addWidget(gbExtra);
	pLay->addStretch(1);

	// Subtab 1: Security & Blocked Peers
	auto *tSec = new QWidget(this);
	auto *sLay = new QVBoxLayout(tSec);
	sLay->setContentsMargins(6, 6, 6, 6);
	sLay->setSpacing(6);

	auto *gbSec = new QGroupBox(QStringLiteral("Безопасность и автоудаление"), tSec);
	auto *sf = new QFormLayout(gbSec);
	sf->setSpacing(6);

	auto *passRow = new QHBoxLayout();
	_lblLocalPasscodeStatus = new QLabel(QStringLiteral("Не задан"), gbSec);
	auto *btnPass = new QipActionButton(QStringLiteral("Настроить код-пароль..."), gbSec);
	connect(btnPass, &QPushButton::clicked, this, [this] {
		Q_EMIT openNativeSectionRequested(QStringLiteral("passcode"));
	});
	passRow->addWidget(_lblLocalPasscodeStatus, 1);
	passRow->addWidget(btnPass);
	sf->addRow(QStringLiteral("Локальный код-пароль:"), passRow);

	auto *twoFaRow = new QHBoxLayout();
	_lblCloudPassStatus = new QLabel(QStringLiteral("Проверка..."), gbSec);
	auto *btn2fa = new QipActionButton(QStringLiteral("Настроить облачный пароль (2FA)..."), gbSec);
	connect(btn2fa, &QPushButton::clicked, this, [this] {
		Q_EMIT openNativeSectionRequested(QStringLiteral("cloud_password"));
	});
	twoFaRow->addWidget(_lblCloudPassStatus, 1);
	twoFaRow->addWidget(btn2fa);
	sf->addRow(QStringLiteral("Двухэтапная аутентификация:"), twoFaRow);

	_cmbDefaultHistoryTtl = new QComboBox(gbSec);
	_cmbDefaultHistoryTtl->addItem(QStringLiteral("Выключено"), 0);
	_cmbDefaultHistoryTtl->addItem(QStringLiteral("Через 1 день"), 86400);
	_cmbDefaultHistoryTtl->addItem(QStringLiteral("Через 1 неделю"), 604800);
	_cmbDefaultHistoryTtl->addItem(QStringLiteral("Через 1 месяц"), 2592000);
	sf->addRow(QStringLiteral("Автоудаление новых чатов:"), _cmbDefaultHistoryTtl);

	_cmbAccountTtl = new QComboBox(gbSec);
	_cmbAccountTtl->addItem(QStringLiteral("1 месяц"), 30);
	_cmbAccountTtl->addItem(QStringLiteral("3 месяца"), 90);
	_cmbAccountTtl->addItem(QStringLiteral("6 месяцев"), 180);
	_cmbAccountTtl->addItem(QStringLiteral("1 год"), 365);
	sf->addRow(QStringLiteral("Удалить аккаунт при неактивности:"), _cmbAccountTtl);
	sLay->addWidget(gbSec);

	auto *gbBlk = new QGroupBox(QStringLiteral("Чёрный список (заблокированные пользователи)"), tSec);
	auto *bl = new QVBoxLayout(gbBlk);
	_listBlocked = new QListWidget(gbBlk);
	_listBlocked->setFixedHeight(130);
	bl->addWidget(_listBlocked);
	auto *blkBtnRow = new QHBoxLayout();
	auto *btnUnblock = new QipActionButton(QStringLiteral("Разблокировать выбранного"), gbBlk);
	connect(btnUnblock, &QPushButton::clicked, this, [this] {
		const int row = _listBlocked->currentRow();
		if (row >= 0 && row < _blockedPeers.size() && _backend) {
			_backend->unblockPeer(_blockedPeers[row].peerId);
		}
	});
	blkBtnRow->addWidget(btnUnblock);
	blkBtnRow->addStretch(1);
	bl->addLayout(blkBtnRow);
	sLay->addWidget(gbBlk);
	sLay->addStretch(1);

	_tabsPrivacy->addTab(wrapScrollable(tPriv), QStringLiteral("Приватность"));
	_tabsPrivacy->addTab(wrapScrollable(tSec), QStringLiteral("Безопасность и ЧС"));
	return _tabsPrivacy;
}

void PreferencesDialog::populatePrivacyUi(const PrivacyRulesSnapshot &r) {
	setComboByData(_cmbPrivPhone, static_cast<int>(r.phoneNumber));
	setComboByData(_cmbPrivLastSeen, static_cast<int>(r.lastSeen));
	setComboByData(_cmbPrivPhoto, static_cast<int>(r.profilePhoto));
	setComboByData(_cmbPrivForwards, static_cast<int>(r.forwards));
	setComboByData(_cmbPrivCalls, static_cast<int>(r.calls));
	setComboByData(_cmbPrivCallsP2P, static_cast<int>(r.callsP2P));
	setComboByData(_cmbPrivInvites, static_cast<int>(r.invites));
	setComboByData(_cmbPrivVoices, static_cast<int>(r.voices));
	setComboByData(_cmbPrivAbout, static_cast<int>(r.about));
	setComboByData(_cmbPrivBirthday, static_cast<int>(r.birthday));

	_cbPrivArchiveNew->setChecked(r.archiveAndMuteNew);
	_cbPrivHideReadTime->setChecked(r.hideReadTime);
	_cbPrivSensitive->setChecked(r.disableSensitiveContent);
	setComboByData(_cmbDefaultHistoryTtl, r.defaultHistoryTtlSec, 0);
	setComboByData(_cmbAccountTtl, r.accountTtlDays, 2);

	_lblLocalPasscodeStatus->setText(r.hasLocalPasscode
		? QStringLiteral("<b style='color:#1B5E20'>Включён</b>")
		: QStringLiteral("Отключён"));
	_lblCloudPassStatus->setText(r.hasCloudPassword
		? QStringLiteral("<b style='color:#1B5E20'>Включён (2FA активна)</b>")
		: QStringLiteral("Отключён"));
}

void PreferencesDialog::refreshBlockedList(const QVector<BlockedUserItem> &peers) {
	_blockedPeers = peers;
	if (!_listBlocked) return;
	_listBlocked->clear();
	if (peers.isEmpty()) {
		_listBlocked->addItem(QStringLiteral("(Чёрный список пуст)"));
		return;
	}
	for (const auto &p : peers) {
		const QString label = p.username.isEmpty()
			? p.displayName
			: QStringLiteral("%1 (%2)").arg(p.displayName, p.username);
		_listBlocked->addItem(label);
	}
}

// ===== 3. Chats, Media & Storage =====
QWidget *PreferencesDialog::buildChatsMediaPage() {
	_tabsChatsMedia = new QTabWidget(this);

	// Subtab 0: Chats & Input
	auto *tChat = new QWidget(this);
	auto *cl = new QVBoxLayout(tChat);
	cl->setContentsMargins(6, 6, 6, 6);
	cl->setSpacing(6);

	auto *gbInput = new QGroupBox(QStringLiteral("Ввод текста, эмодзи и воспроизведение (Telegram)"), tChat);
	auto *il = new QVBoxLayout(gbInput);
	il->setSpacing(5);
	_cbTgLargeEmoji = new QCheckBox(QStringLiteral("Отображать одиночные эмодзи увеличенными"), gbInput);
	_cbTgReplaceEmoji = new QCheckBox(QStringLiteral("Автоматически заменять текстовые смайлы на эмодзи в ядре Telegram"), gbInput);
	_cbTgSpellchecker = new QCheckBox(QStringLiteral("Проверка орфографии при вводе сообщений"), gbInput);
	_cbTgAutoDownloadDict = new QCheckBox(QStringLiteral("Автоматически загружать словари орфографии"), gbInput);
	_cbTgAutoPlayGif = new QCheckBox(QStringLiteral("Автоматически воспроизводить GIF-анимации"), gbInput);
	_cbTgAutoPlayVideo = new QCheckBox(QStringLiteral("Автоматически воспроизводить видео"), gbInput);
	il->addWidget(_cbTgLargeEmoji);
	il->addWidget(_cbTgReplaceEmoji);
	il->addWidget(_cbTgSpellchecker);
	il->addWidget(_cbTgAutoDownloadDict);
	il->addWidget(_cbTgAutoPlayGif);
	il->addWidget(_cbTgAutoPlayVideo);
	cl->addWidget(gbInput);
	cl->addStretch(1);

	// Subtab 1: Data, Downloads & Cache
	auto *tData = new QWidget(this);
	auto *dl = new QVBoxLayout(tData);
	dl->setContentsMargins(6, 6, 6, 6);
	dl->setSpacing(6);

	auto *gbPath = new QGroupBox(QStringLiteral("Загрузки и локальный кэш"), tData);
	auto *pf = new QVBoxLayout(gbPath);
	pf->setSpacing(5);

	auto *dirRow = new QHBoxLayout();
	dirRow->addWidget(new QLabel(QStringLiteral("Папка загрузок:"), gbPath));
	_edTgDownloadPath = new QLineEdit(gbPath);
	_edTgDownloadPath->setPlaceholderText(QStringLiteral("По умолчанию (Загрузки)"));
	auto *btnPickDir = new QipActionButton(QStringLiteral("Обзор..."), gbPath);
	btnPickDir->setFixedWidth(74);
	connect(btnPickDir, &QPushButton::clicked, this, [this] {
		const QString d = QFileDialog::getExistingDirectory(this, QStringLiteral("Папка для загрузок"), _edTgDownloadPath->text());
		if (!d.isEmpty()) _edTgDownloadPath->setText(d);
	});
	dirRow->addWidget(_edTgDownloadPath, 1);
	dirRow->addWidget(btnPickDir);
	pf->addLayout(dirRow);

	_cbTgAskDownloadPath = new QCheckBox(QStringLiteral("Спрашивать путь сохранения для каждого файла"), gbPath);
	pf->addWidget(_cbTgAskDownloadPath);

	auto *cacheRow = new QHBoxLayout();
	_lblCacheSize = new QLabel(QStringLiteral("Текущий размер кэша: —"), gbPath);
	auto *btnClearCache = new QipActionButton(QStringLiteral("Очистить кэш медиа"), gbPath);
	connect(btnClearCache, &QPushButton::clicked, this, [this] {
		if (_backend) _backend->clearLocalCache();
	});
	cacheRow->addWidget(_lblCacheSize, 1);
	cacheRow->addWidget(btnClearCache);
	pf->addLayout(cacheRow);
	dl->addWidget(gbPath);

	auto *gbAd = new QGroupBox(QStringLiteral("Автозагрузка медиа"), tData);
	auto *adGrid = new QGridLayout(gbAd);
	adGrid->addWidget(new QLabel(QStringLiteral("<b>Фотографии:</b>"), gbAd), 0, 0);
	_cbAdPhotoPriv = new QCheckBox(QStringLiteral("Личные"), gbAd);
	_cbAdPhotoGrp = new QCheckBox(QStringLiteral("Группы"), gbAd);
	_cbAdPhotoCh = new QCheckBox(QStringLiteral("Каналы"), gbAd);
	adGrid->addWidget(_cbAdPhotoPriv, 0, 1);
	adGrid->addWidget(_cbAdPhotoGrp, 0, 2);
	adGrid->addWidget(_cbAdPhotoCh, 0, 3);

	adGrid->addWidget(new QLabel(QStringLiteral("<b>Файлы (до 10 МБ):</b>"), gbAd), 1, 0);
	_cbAdFilePriv = new QCheckBox(QStringLiteral("Личные"), gbAd);
	_cbAdFileGrp = new QCheckBox(QStringLiteral("Группы"), gbAd);
	_cbAdFileCh = new QCheckBox(QStringLiteral("Каналы"), gbAd);
	adGrid->addWidget(_cbAdFilePriv, 1, 1);
	adGrid->addWidget(_cbAdFileGrp, 1, 2);
	adGrid->addWidget(_cbAdFileCh, 1, 3);
	dl->addWidget(gbAd);
	dl->addStretch(1);

	_tabsChatsMedia->addTab(wrapScrollable(tChat), QStringLiteral("Чаты и ввод"));
	_tabsChatsMedia->addTab(wrapScrollable(tData), QStringLiteral("Данные и кэш"));
	return _tabsChatsMedia;
}

// ===== 4. Chat Folders =====
QWidget *PreferencesDialog::buildFoldersPage() {
	auto *w = new QWidget(this);
	auto *lay = new QVBoxLayout(w);
	lay->setContentsMargins(4, 4, 4, 4);
	lay->setSpacing(6);

	auto *gbList = new QGroupBox(QStringLiteral("Мои папки Telegram"), w);
	auto *ll = new QVBoxLayout(gbList);
	_listFolders = new QListWidget(gbList);
	_listFolders->setFixedHeight(115);
	connect(_listFolders, &QListWidget::currentRowChanged, this, [this](int row) {
		if (row < 0 || row >= _folders.size()) return;
		const auto &f = _folders[row];
		_edFolderTitle->setText(f.title);
		_cbFldContacts->setChecked(f.includeContacts);
		_cbFldNonContacts->setChecked(f.includeNonContacts);
		_cbFldGroups->setChecked(f.includeGroups);
		_cbFldChannels->setChecked(f.includeChannels);
		_cbFldBots->setChecked(f.includeBots);
		_cbFldExclMuted->setChecked(f.excludeMuted);
		_cbFldExclRead->setChecked(f.excludeRead);
		_cbFldExclArchived->setChecked(f.excludeArchived);
	});
	ll->addWidget(_listFolders);

	auto *listBtns = new QHBoxLayout();
	auto *btnDelFld = new QipActionButton(QStringLiteral("Удалить выбранную папку"), gbList);
	connect(btnDelFld, &QPushButton::clicked, this, [this] {
		const int row = _listFolders->currentRow();
		if (row >= 0 && row < _folders.size() && _backend) {
			_backend->deleteChatFolder(_folders[row].id);
		}
	});
	listBtns->addWidget(btnDelFld);
	listBtns->addStretch(1);
	ll->addLayout(listBtns);
	lay->addWidget(gbList);

	auto *gbEdit = new QGroupBox(QStringLiteral("Создать / изменить папку"), w);
	auto *el = new QVBoxLayout(gbEdit);
	auto *titleRow = new QHBoxLayout();
	titleRow->addWidget(new QLabel(QStringLiteral("Название папки:"), gbEdit));
	_edFolderTitle = new QLineEdit(gbEdit);
	_edFolderTitle->setPlaceholderText(QStringLiteral("Например: Работа, Новости, Друзья"));
	titleRow->addWidget(_edFolderTitle, 1);
	el->addLayout(titleRow);

	auto *g = new QGridLayout();
	_cbFldContacts = new QCheckBox(QStringLiteral("Контакты"), gbEdit);
	_cbFldNonContacts = new QCheckBox(QStringLiteral("Не контакты"), gbEdit);
	_cbFldGroups = new QCheckBox(QStringLiteral("Группы"), gbEdit);
	_cbFldChannels = new QCheckBox(QStringLiteral("Каналы"), gbEdit);
	_cbFldBots = new QCheckBox(QStringLiteral("Боты"), gbEdit);
	_cbFldExclMuted = new QCheckBox(QStringLiteral("Исключить без звука"), gbEdit);
	_cbFldExclRead = new QCheckBox(QStringLiteral("Исключить прочитанные"), gbEdit);
	_cbFldExclArchived = new QCheckBox(QStringLiteral("Исключить архив"), gbEdit);
	_cbFldContacts->setChecked(true);
	_cbFldExclArchived->setChecked(true);

	g->addWidget(_cbFldContacts, 0, 0);
	g->addWidget(_cbFldNonContacts, 0, 1);
	g->addWidget(_cbFldGroups, 0, 2);
	g->addWidget(_cbFldChannels, 1, 0);
	g->addWidget(_cbFldBots, 1, 1);
	g->addWidget(_cbFldExclMuted, 2, 0);
	g->addWidget(_cbFldExclRead, 2, 1);
	g->addWidget(_cbFldExclArchived, 2, 2);
	el->addLayout(g);

	auto *saveRow = new QHBoxLayout();
	auto *btnAddNew = new QipActionButton(QStringLiteral("Создать новую папку"), gbEdit);
	connect(btnAddNew, &QPushButton::clicked, this, [this] {
		if (!_backend || _edFolderTitle->text().trimmed().isEmpty()) return;
		ChatFolderItem f;
		f.id = 0;
		f.title = _edFolderTitle->text().trimmed();
		f.includeContacts = _cbFldContacts->isChecked();
		f.includeNonContacts = _cbFldNonContacts->isChecked();
		f.includeGroups = _cbFldGroups->isChecked();
		f.includeChannels = _cbFldChannels->isChecked();
		f.includeBots = _cbFldBots->isChecked();
		f.excludeMuted = _cbFldExclMuted->isChecked();
		f.excludeRead = _cbFldExclRead->isChecked();
		f.excludeArchived = _cbFldExclArchived->isChecked();
		_backend->saveChatFolder(f);
	});
	auto *btnUpdate = new QipActionButton(QStringLiteral("Обновить выбранную"), gbEdit);
	connect(btnUpdate, &QPushButton::clicked, this, [this] {
		const int row = _listFolders->currentRow();
		if (!_backend || row < 0 || row >= _folders.size() || _edFolderTitle->text().trimmed().isEmpty()) return;
		ChatFolderItem f = _folders[row];
		f.title = _edFolderTitle->text().trimmed();
		f.includeContacts = _cbFldContacts->isChecked();
		f.includeNonContacts = _cbFldNonContacts->isChecked();
		f.includeGroups = _cbFldGroups->isChecked();
		f.includeChannels = _cbFldChannels->isChecked();
		f.includeBots = _cbFldBots->isChecked();
		f.excludeMuted = _cbFldExclMuted->isChecked();
		f.excludeRead = _cbFldExclRead->isChecked();
		f.excludeArchived = _cbFldExclArchived->isChecked();
		_backend->saveChatFolder(f);
	});
	saveRow->addWidget(btnAddNew);
	saveRow->addWidget(btnUpdate);
	saveRow->addStretch(1);
	el->addLayout(saveRow);
	lay->addWidget(gbEdit);
	lay->addStretch(1);
	return w;
}

void PreferencesDialog::refreshFoldersList() {
	if (!_listFolders) return;
	_folders = _backend ? _backend->chatFolders() : QVector<ChatFolderItem>{};
	_listFolders->clear();
	if (_folders.isEmpty()) {
		_listFolders->addItem(QStringLiteral("(Папки не созданы)"));
		return;
	}
	for (const auto &f : _folders) {
		QStringList tags;
		if (f.includeContacts) tags << QStringLiteral("Контакты");
		if (f.includeGroups) tags << QStringLiteral("Группы");
		if (f.includeChannels) tags << QStringLiteral("Каналы");
		if (f.includeBots) tags << QStringLiteral("Боты");
		_listFolders->addItem(QStringLiteral("%1  [%2]").arg(f.title, tags.join(QStringLiteral(", "))));
	}
}

// ===== 5. Active Devices / Sessions =====
QWidget *PreferencesDialog::buildDevicesPage() {
	auto *w = new QWidget(this);
	auto *lay = new QVBoxLayout(w);
	lay->setContentsMargins(4, 4, 4, 4);
	lay->setSpacing(8);

	auto *gbSess = new QGroupBox(QStringLiteral("Активные сеансы Telegram"), w);
	auto *sl = new QVBoxLayout(gbSess);
	_listSessions = new QListWidget(gbSess);
	_listSessions->setFixedHeight(210);
	sl->addWidget(_listSessions);

	auto *btnRow = new QHBoxLayout();
	auto *btnTermOne = new QipActionButton(QStringLiteral("Завершить выбранный"), gbSess);
	connect(btnTermOne, &QPushButton::clicked, this, [this] {
		const int row = _listSessions->currentRow();
		if (row >= 0 && row < _sessions.size() && !_sessions[row].isCurrent && _backend) {
			_backend->terminateSession(_sessions[row].hash);
		}
	});
	auto *btnTermAll = new QipActionButton(QStringLiteral("Завершить все остальные сеансы"), gbSess);
	connect(btnTermAll, &QPushButton::clicked, this, [this] {
		if (_backend) _backend->terminateAllOtherSessions();
	});
	auto *btnReload = new QipActionButton(QStringLiteral("Обновить"), gbSess);
	btnReload->setFixedWidth(82);
	connect(btnReload, &QPushButton::clicked, this, [this] {
		if (_backend) _backend->requestActiveSessions();
	});
	btnRow->addWidget(btnTermOne);
	btnRow->addWidget(btnTermAll);
	btnRow->addStretch(1);
	btnRow->addWidget(btnReload);
	sl->addLayout(btnRow);
	lay->addWidget(gbSess);

	auto *gbTtl = new QGroupBox(QStringLiteral("Автозавершение неактивных сеансов"), w);
	auto *tl = new QHBoxLayout(gbTtl);
	tl->addWidget(new QLabel(QStringLiteral("Завершать старые сеансы, если они неактивны:"), gbTtl));
	_cmbSessionsTtl = new QComboBox(gbTtl);
	_cmbSessionsTtl->addItem(QStringLiteral("1 неделя"), 7);
	_cmbSessionsTtl->addItem(QStringLiteral("1 месяц"), 30);
	_cmbSessionsTtl->addItem(QStringLiteral("3 месяца"), 90);
	_cmbSessionsTtl->addItem(QStringLiteral("6 месяцев"), 180);
	_cmbSessionsTtl->addItem(QStringLiteral("1 год"), 365);
	connect(_cmbSessionsTtl, QOverload<int>::of(&QComboBox::activated), this, [this](int) {
		if (_backend) _backend->setSessionsTtlDays(_cmbSessionsTtl->currentData().toInt());
	});
	tl->addWidget(_cmbSessionsTtl);
	tl->addStretch(1);
	lay->addWidget(gbTtl);
	lay->addStretch(1);
	return w;
}

void PreferencesDialog::refreshSessionsList(const QVector<ActiveSessionItem> &sessions, int ttlDays) {
	_sessions = sessions;
	if (!_listSessions) return;
	_listSessions->clear();
	for (const auto &s : sessions) {
		const QString curTag = s.isCurrent ? QStringLiteral("[Текущий] ") : QString();
		_listSessions->addItem(QStringLiteral("%1%2 — %3 (%4, %5)")
			.arg(curTag, s.deviceModel, s.appName, s.location.isEmpty() ? s.ip : s.location, s.activeTime));
	}
	if (ttlDays > 0) {
		setComboByData(_cmbSessionsTtl, ttlDays, 3);
	}
}

// ===== 6. Calls & Audio =====
QWidget *PreferencesDialog::buildCallsPage() {
	auto *w = new QWidget(this);
	auto *lay = new QVBoxLayout(w);
	lay->setContentsMargins(4, 4, 4, 4);
	lay->setSpacing(8);

	auto *gbDev = new QGroupBox(QStringLiteral("Устройства аудио и видео для звонков Telegram"), w);
	auto *form = new QFormLayout(gbDev);
	form->setSpacing(6);

	_cmbPlaybackDev = new QComboBox(gbDev);
	_cmbCaptureDev = new QComboBox(gbDev);
	_cmbCameraDev = new QComboBox(gbDev);
	form->addRow(QStringLiteral("Динамики / наушники:"), _cmbPlaybackDev);
	form->addRow(QStringLiteral("Микрофон:"), _cmbCaptureDev);
	form->addRow(QStringLiteral("Веб-камера:"), _cmbCameraDev);
	lay->addWidget(gbDev);

	auto *gbVol = new QGroupBox(QStringLiteral("Громкость и обработка звука"), w);
	auto *vf = new QFormLayout(gbVol);
	vf->setSpacing(6);
	_spnCallOutVol = new QSpinBox(gbVol);
	_spnCallOutVol->setRange(0, 200);
	_spnCallOutVol->setSuffix(QStringLiteral(" %"));
	_spnCallInVol = new QSpinBox(gbVol);
	_spnCallInVol->setRange(0, 200);
	_spnCallInVol->setSuffix(QStringLiteral(" %"));
	_cbCallDucking = new QCheckBox(QStringLiteral("Приглушать громкость других приложений во время звонка"), gbVol);
	vf->addRow(QStringLiteral("Громкость динамиков:"), _spnCallOutVol);
	vf->addRow(QStringLiteral("Усиление микрофона:"), _spnCallInVol);
	vf->addRow(QString(), _cbCallDucking);
	lay->addWidget(gbVol);
	lay->addStretch(1);
	return w;
}

// ===== 7. Advanced & Proxy =====
QWidget *PreferencesDialog::buildAdvancedPage() {
	_tabsAdvanced = new QTabWidget(this);

	// Subtab 0: Connection & Proxy
	auto *tPx = new QWidget(this);
	auto *pl = new QVBoxLayout(tPx);
	pl->setContentsMargins(6, 6, 6, 6);
	pl->setSpacing(6);

	auto *gbMode = new QGroupBox(QStringLiteral("Режим подключения Telegram"), tPx);
	auto *mf = new QVBoxLayout(gbMode);
	auto *modeRow = new QHBoxLayout();
	modeRow->addWidget(new QLabel(QStringLiteral("Прокси:"), gbMode));
	_cmbProxyMode = new QComboBox(gbMode);
	_cmbProxyMode->addItem(QStringLiteral("Отключён (напрямую)"), 0);
	_cmbProxyMode->addItem(QStringLiteral("Системные настройки прокси"), 1);
	_cmbProxyMode->addItem(QStringLiteral("Использовать выбранный прокси"), 2);
	modeRow->addWidget(_cmbProxyMode, 1);
	mf->addLayout(modeRow);
	_cbTryIPv6 = new QCheckBox(QStringLiteral("Пробовать подключение по IPv6"), gbMode);
	_cbProxyForCalls = new QCheckBox(QStringLiteral("Использовать прокси для голосовых звонков"), gbMode);
	mf->addWidget(_cbTryIPv6);
	mf->addWidget(_cbProxyForCalls);
	pl->addWidget(gbMode);

	auto *gbList = new QGroupBox(QStringLiteral("Список прокси-серверов"), tPx);
	auto *gl = new QVBoxLayout(gbList);
	_listProxies = new QListWidget(gbList);
	_listProxies->setFixedHeight(92);
	gl->addWidget(_listProxies);
	auto *pxBtns = new QHBoxLayout();
	auto *btnUsePx = new QipActionButton(QStringLiteral("Использовать выбранный"), gbList);
	connect(btnUsePx, &QPushButton::clicked, this, [this] {
		if (_backend && _listProxies->currentRow() >= 0) {
			_backend->selectProxy(_listProxies->currentRow());
			_cmbProxyMode->setCurrentIndex(2);
		}
	});
	auto *btnDelPx = new QipActionButton(QStringLiteral("Удалить"), gbList);
	connect(btnDelPx, &QPushButton::clicked, this, [this] {
		if (_backend && _listProxies->currentRow() >= 0) {
			_backend->removeProxy(_listProxies->currentRow());
		}
	});
	pxBtns->addWidget(btnUsePx);
	pxBtns->addWidget(btnDelPx);
	pxBtns->addStretch(1);
	gl->addLayout(pxBtns);

	auto *addForm = new QGridLayout();
	_cmbNewProxyType = new QComboBox(gbList);
	_cmbNewProxyType->addItems({ QStringLiteral("SOCKS5"), QStringLiteral("HTTP"), QStringLiteral("MTProto") });
	_edNewProxyHost = new QLineEdit(gbList);
	_edNewProxyHost->setPlaceholderText(QStringLiteral("Сервер (127.0.0.1)"));
	_spnNewProxyPort = new QSpinBox(gbList);
	_spnNewProxyPort->setRange(1, 65535);
	_spnNewProxyPort->setValue(1080);
	_edNewProxyUser = new QLineEdit(gbList);
	_edNewProxyUser->setPlaceholderText(QStringLiteral("Логин (опц.)"));
	_edNewProxyPass = new QLineEdit(gbList);
	_edNewProxyPass->setPlaceholderText(QStringLiteral("Пароль / Secret (опц.)"));
	auto *btnAddPx = new QipActionButton(QStringLiteral("Добавить и включить"), gbList);
	connect(btnAddPx, &QPushButton::clicked, this, [this] {
		if (!_backend || _edNewProxyHost->text().trimmed().isEmpty()) return;
		ProxyServerItem p;
		p.type = _cmbNewProxyType->currentIndex();
		p.host = _edNewProxyHost->text().trimmed();
		p.port = _spnNewProxyPort->value();
		p.user = _edNewProxyUser->text();
		p.passwordOrSecret = _edNewProxyPass->text();
		_backend->addOrSelectProxy(p);
		_cmbProxyMode->setCurrentIndex(2);
	});
	addForm->addWidget(_cmbNewProxyType, 0, 0);
	addForm->addWidget(_edNewProxyHost, 0, 1);
	addForm->addWidget(_spnNewProxyPort, 0, 2);
	addForm->addWidget(_edNewProxyUser, 1, 0);
	addForm->addWidget(_edNewProxyPass, 1, 1);
	addForm->addWidget(btnAddPx, 1, 2);
	gl->addLayout(addForm);
	pl->addWidget(gbList);

	auto *gbLink = new QGroupBox(QStringLiteral("Подключение по ссылке (tg-ws-proxy / tg://proxy)"), tPx);
	auto *llk = new QVBoxLayout(gbLink);
	llk->setSpacing(5);
	auto *linkRow = new QHBoxLayout();
	auto *edProxyLink = new QLineEdit(gbLink);
	edProxyLink->setPlaceholderText(QStringLiteral("tg://proxy?server=127.0.0.1&port=1080&secret=dd..."));
	auto *btnApplyLink = new QipActionButton(QStringLiteral("Подключить"), gbLink);
	btnApplyLink->setFixedWidth(96);
	connect(btnApplyLink, &QPushButton::clicked, this, [this, edProxyLink] {
		const auto parsed = ProxyConfirmDialog::parseProxyUrl(edProxyLink->text());
		if (!parsed.has_value()) {
			showFeedbackBanner(false, QStringLiteral("Некорректная ссылка прокси. Ожидается tg://proxy?... или tg://socks?..."));
			return;
		}
		if (_backend) {
			_backend->addOrSelectProxy(*parsed);
			_cmbProxyMode->setCurrentIndex(2);
			edProxyLink->clear();
		}
	});
	linkRow->addWidget(edProxyLink, 1);
	linkRow->addWidget(btnApplyLink);
	llk->addLayout(linkRow);
	auto *regRow = new QHBoxLayout();
	auto *btnRegTg = new QipActionButton(QStringLiteral("Привязать ссылки tg:// к 2kGram"), gbLink);
	connect(btnRegTg, &QPushButton::clicked, this, [this] {
		if (_backend) _backend->registerUrlScheme();
	});
	regRow->addWidget(btnRegTg);
	regRow->addStretch(1);
	llk->addLayout(regRow);
	pl->addWidget(gbLink);
	pl->addStretch(1);

	// Subtab 1: System, Performance & Language
	auto *tSys = new QWidget(this);
	auto *sl = new QVBoxLayout(tSys);
	sl->setContentsMargins(6, 6, 6, 6);
	sl->setSpacing(6);

	auto *gbSys = new QGroupBox(QStringLiteral("Интеграция с Windows и производительность"), tSys);
	auto *syf = new QVBoxLayout(gbSys);
	syf->setSpacing(5);
	_cbAutostart = new QCheckBox(QStringLiteral("Запускать 2kGram при старте Windows"), gbSys);
	auto *wmRow = new QHBoxLayout();
	wmRow->addWidget(new QLabel(QStringLiteral("Отображение в системе:"), gbSys));
	_cmbWorkMode = new QComboBox(gbSys);
	_cmbWorkMode->addItem(QStringLiteral("Панель задач и системный трей"), 0);
	_cmbWorkMode->addItem(QStringLiteral("Только системный трей"), 1);
	_cmbWorkMode->addItem(QStringLiteral("Только панель задач"), 2);
	wmRow->addWidget(_cmbWorkMode, 1);
	_cbHwAccelVideo = new QCheckBox(QStringLiteral("Аппаратное ускорение декодирования видео (GPU)"), gbSys);
	_cbPowerSaving = new QCheckBox(QStringLiteral("Режим энергосбережения (отключить тяжёлые анимации ядра)"), gbSys);
	syf->addWidget(_cbAutostart);
	syf->addLayout(wmRow);
	syf->addWidget(_cbHwAccelVideo);
	syf->addWidget(_cbPowerSaving);
	sl->addWidget(gbSys);

	auto *gbLang = new QGroupBox(QStringLiteral("Язык ядра Telegram"), tSys);
	auto *ll = new QHBoxLayout(gbLang);
	_lblLanguage = new QLabel(QStringLiteral("Текущий язык: Русский"), gbLang);
	auto *btnLang = new QipActionButton(QStringLiteral("Сменить язык Telegram..."), gbLang);
	connect(btnLang, &QPushButton::clicked, this, [this] {
		Q_EMIT openNativeSectionRequested(QStringLiteral("language"));
	});
	ll->addWidget(_lblLanguage, 1);
	ll->addWidget(btnLang);
	sl->addWidget(gbLang);
	sl->addStretch(1);

	_tabsAdvanced->addTab(wrapScrollable(tPx), QStringLiteral("Подключение и прокси"));
	_tabsAdvanced->addTab(wrapScrollable(tSys), QStringLiteral("Система и язык"));
	return _tabsAdvanced;
}

void PreferencesDialog::refreshProxyList() {
	if (!_listProxies) return;
	const auto list = _backend ? _backend->proxyServers() : QVector<ProxyServerItem>{};
	_listProxies->clear();
	if (list.isEmpty()) {
		_listProxies->addItem(QStringLiteral("(Сохранённых прокси нет)"));
		return;
	}
	for (const auto &p : list) {
		const QString kind = (p.type == 1) ? QStringLiteral("HTTP") : (p.type == 2 ? QStringLiteral("MTProto") : QStringLiteral("SOCKS5"));
		const QString mark = p.selected ? QStringLiteral("✓ ") : QStringLiteral("  ");
		_listProxies->addItem(QStringLiteral("%1[%2] %3:%4").arg(mark, kind, p.host).arg(p.port));
	}
}

// ===== 8. AyuGram Preferences (dedicated Tab mirroring AyuGramDesktop) =====
QWidget *PreferencesDialog::buildAyuGramPage() {
	_tabsAyuGram = new QTabWidget(this);

	// Subtab 0: Ghost Mode & Spy
	auto *tGhost = new QWidget(this);
	auto *gl = new QVBoxLayout(tGhost);
	gl->setContentsMargins(6, 6, 6, 6);
	gl->setSpacing(6);

	auto *gbGhost = new QGroupBox(QStringLiteral("Режим призрака (Ghost Mode)"), tGhost);
	auto *g1 = new QVBoxLayout(gbGhost);
	g1->setSpacing(4);
	_cbAyuGlobalGhost = new QCheckBox(QStringLiteral("Использовать глобальные настройки Ghost Mode для всех аккаунтов"), gbGhost);
	_cbGhostActive = new QCheckBox(QStringLiteral("Включить режим призрака (Ghost Mode активен)"), gbGhost);
	_cbGhostActive->setFont(Theme::uiFont(8, true));
	_cbSendReadMsg = new QCheckBox(QStringLiteral("Не отправлять статус прочтения сообщений"), gbGhost);
	_cbSendReadStories = new QCheckBox(QStringLiteral("Не отправлять статус просмотра историй"), gbGhost);
	_cbSendOnline = new QCheckBox(QStringLiteral("Не отправлять пакеты «В сети»"), gbGhost);
	_cbSendTyping = new QCheckBox(QStringLiteral("Не отправлять статус «печатает...» / загрузки"), gbGhost);
	_cbSendOfflineAfter = new QCheckBox(QStringLiteral("Отправлять «Не в сети» сразу после выхода в онлайн"), gbGhost);
	_cbMarkReadAfterAction = new QCheckBox(QStringLiteral("Помечать прочитанным после ответа/реакции"), gbGhost);
	_cbUseScheduled = new QCheckBox(QStringLiteral("Отправлять сообщения отложенными (в Ghost Mode)"), gbGhost);
	_cbSuggestGhostStory = new QCheckBox(QStringLiteral("Предлагать включить Ghost Mode перед просмотром истории"), gbGhost);
	auto *swsRow = new QHBoxLayout();
	swsRow->addWidget(new QLabel(QStringLiteral("Отправлять без звука по умолчанию:"), gbGhost));
	_cmbSendWithoutSound = new QComboBox(gbGhost);
	_cmbSendWithoutSound->addItems({ QStringLiteral("Никогда"), QStringLiteral("В Ghost Mode"), QStringLiteral("Всегда") });
	swsRow->addWidget(_cmbSendWithoutSound);
	swsRow->addStretch(1);

	g1->addWidget(_cbAyuGlobalGhost);
	g1->addWidget(_cbGhostActive);
	g1->addWidget(_cbSendReadMsg);
	g1->addWidget(_cbSendReadStories);
	g1->addWidget(_cbSendOnline);
	g1->addWidget(_cbSendTyping);
	g1->addWidget(_cbSendOfflineAfter);
	g1->addWidget(_cbMarkReadAfterAction);
	g1->addWidget(_cbUseScheduled);
	g1->addWidget(_cbSuggestGhostStory);
	g1->addLayout(swsRow);
	gl->addWidget(gbGhost);

	auto *gbSpy = new QGroupBox(QStringLiteral("Anti-Recall (Шпион) и прочее"), tGhost);
	auto *g2 = new QVBoxLayout(gbSpy);
	g2->setSpacing(4);
	_cbSaveDeleted = new QCheckBox(QStringLiteral("Сохранять удалённые сообщения (Anti-Recall)"), gbSpy);
	_cbSaveHistory = new QCheckBox(QStringLiteral("Сохранять историю редактирования сообщений"), gbSpy);
	_cbSaveForBots = new QCheckBox(QStringLiteral("Сохранять удалённые/изменённые сообщения в чатах с ботами"), gbSpy);
	_cbLocalPremium = new QCheckBox(QStringLiteral("Локальный Telegram Premium (AyuGram)"), gbSpy);
	_cbDisableAds = new QCheckBox(QStringLiteral("Отключить спонсируемые сообщения (рекламу в каналах)"), gbSpy);
	g2->addWidget(_cbSaveDeleted);
	g2->addWidget(_cbSaveHistory);
	g2->addWidget(_cbSaveForBots);
	g2->addWidget(_cbLocalPremium);
	g2->addWidget(_cbDisableAds);
	gl->addWidget(gbSpy);
	gl->addStretch(1);

	// Subtab 1: General & WebView
	auto *tGen = new QWidget(this);
	auto *gnl = new QVBoxLayout(tGen);
	gnl->setContentsMargins(6, 6, 6, 6);
	gnl->setSpacing(6);

	auto *gbAGen = new QGroupBox(QStringLiteral("Основные настройки AyuGram"), tGen);
	auto *af = new QFormLayout(gbAGen);
	af->setSpacing(5);
	_cmbTransProvider = new QComboBox(gbAGen);
	_cmbTransProvider->addItems({ QStringLiteral("Telegram"), QStringLiteral("Google"), QStringLiteral("Yandex"), QStringLiteral("Нативный") });
	_cmbPeerIdMode = new QComboBox(gbAGen);
	_cmbPeerIdMode->addItems({ QStringLiteral("Скрыть"), QStringLiteral("Telegram API"), QStringLiteral("Bot API (-100...)") });
	af->addRow(QStringLiteral("Провайдер перевода:"), _cmbTransProvider);
	af->addRow(QStringLiteral("Отображение Peer ID:"), _cmbPeerIdMode);

	_cbDisableStories = new QCheckBox(QStringLiteral("Отключить истории (Stories)"), gbAGen);
	_cbDisableLinkWarn = new QCheckBox(QStringLiteral("Не предупреждать при открытии внешних ссылок"), gbAGen);
	_cbCollapseSimilar = new QCheckBox(QStringLiteral("Сворачивать похожие каналы"), gbAGen);
	_cbHideSimilar = new QCheckBox(QStringLiteral("Скрыть вкладку похожих каналов"), gbAGen);
	_cbNoNotifyDelay = new QCheckBox(QStringLiteral("Отключить задержку уведомлений"), gbAGen);
	_cbFilterZalgo = new QCheckBox(QStringLiteral("Фильтровать Zalgo-символы"), gbAGen);
	_cbImproveLinkPrev = new QCheckBox(QStringLiteral("Улучшать предпросмотр ссылок (fxtwitter / vxreddit)"), gbAGen);
	_cbShowSeconds = new QCheckBox(QStringLiteral("Показывать секунды во времени сообщений (HH:mm:ss)"), gbAGen);
	af->addRow(_cbDisableStories);
	af->addRow(_cbDisableLinkWarn);
	af->addRow(_cbCollapseSimilar);
	af->addRow(_cbHideSimilar);
	af->addRow(_cbNoNotifyDelay);
	af->addRow(_cbFilterZalgo);
	af->addRow(_cbImproveLinkPrev);
	af->addRow(_cbShowSeconds);
	gnl->addWidget(gbAGen);

	auto *gbConf = new QGroupBox(QStringLiteral("Подтверждения отправки и WebView"), tGen);
	auto *cg = new QGridLayout(gbConf);
	_cbConfirmSticker = new QCheckBox(QStringLiteral("Стикеры"), gbConf);
	_cbConfirmGif = new QCheckBox(QStringLiteral("GIF"), gbConf);
	_cbConfirmVoice = new QCheckBox(QStringLiteral("Голосовые"), gbConf);
	_cbConfirmRound = new QCheckBox(QStringLiteral("Видеокружки"), gbConf);
	_cbSpoofWebview = new QCheckBox(QStringLiteral("WebView: притворяться Android"), gbConf);
	_cbWebviewHeight = new QCheckBox(QStringLiteral("WebView: увеличить высоту"), gbConf);
	_cbWebviewWidth = new QCheckBox(QStringLiteral("WebView: увеличить ширину"), gbConf);
	cg->addWidget(_cbConfirmSticker, 0, 0);
	cg->addWidget(_cbConfirmGif, 0, 1);
	cg->addWidget(_cbConfirmVoice, 1, 0);
	cg->addWidget(_cbConfirmRound, 1, 1);
	cg->addWidget(_cbSpoofWebview, 2, 0, 1, 2);
	cg->addWidget(_cbWebviewHeight, 3, 0);
	cg->addWidget(_cbWebviewWidth, 3, 1);
	gnl->addWidget(gbConf);
	gnl->addStretch(1);

	// Subtab 2: Chats & Messages
	auto *tChats = new QWidget(this);
	auto *chl = new QVBoxLayout(tChats);
	chl->setContentsMargins(6, 6, 6, 6);
	chl->setSpacing(6);

	auto *gbAChat = new QGroupBox(QStringLiteral("Сообщения, метки и каналы"), tChats);
	auto *cf = new QFormLayout(gbAChat);
	cf->setSpacing(4);
	_edDeletedMark = new QLineEdit(gbAChat);
	_edEditedMark = new QLineEdit(gbAChat);
	_cmbChannelBottom = new QComboBox(gbAChat);
	_cmbChannelBottom->addItems({ QStringLiteral("Скрыть"), QStringLiteral("Звук (Mute/Unmute)"), QStringLiteral("Обсудить (с fallback)") });
	_spnBubbleRadius = new QSpinBox(gbAChat);
	_spnBubbleRadius->setRange(0, 30);
	_spnWideMult = new QDoubleSpinBox(gbAChat);
	_spnWideMult->setRange(1.0, 3.0);
	_spnWideMult->setSingleStep(0.1);
	cf->addRow(QStringLiteral("Метка удалённого:"), _edDeletedMark);
	cf->addRow(QStringLiteral("Метка изменённого:"), _edEditedMark);
	cf->addRow(QStringLiteral("Нижняя кнопка канала:"), _cmbChannelBottom);
	cf->addRow(QStringLiteral("Радиус пузырей (натив):"), _spnBubbleRadius);
	cf->addRow(QStringLiteral("Широкий множитель чата:"), _spnWideMult);

	_cbSemiTransDeleted = new QCheckBox(QStringLiteral("Полупрозрачные удалённые сообщения"), gbAChat);
	_cbReplaceMarksIcons = new QCheckBox(QStringLiteral("Заменять текстовые метки на иконки"), gbAChat);
	_cbSimpleQuotes = new QCheckBox(QStringLiteral("Простые цитаты и ответы"), gbAChat);
	_cbRemoveMsgTail = new QCheckBox(QStringLiteral("Убрать хвостик пузырей"), gbAChat);
	_cbHideFastShare = new QCheckBox(QStringLiteral("Скрыть кнопку быстрой пересылки"), gbAChat);
	_cbOnlyAddedEmojis = new QCheckBox(QStringLiteral("Показывать только добавленные стикеры и эмодзи"), gbAChat);
	_cbUnlimitedRecent = new QCheckBox(QStringLiteral("Безлимит недавних стикеров"), gbAChat);
	_cbQuickAdmin = new QCheckBox(QStringLiteral("Быстрые действия администратора"), gbAChat);
	_cbDisableGreeting = new QCheckBox(QStringLiteral("Отключить приветственный стикер"), gbAChat);
	_cbMessageShot = new QCheckBox(QStringLiteral("Кнопка «Снимок сообщения» (MessageShot)"), gbAChat);
	_cbReactChannels = new QCheckBox(QStringLiteral("Реакции в каналах"), gbAChat);
	_cbReactGroups = new QCheckBox(QStringLiteral("Реакции в группах"), gbAChat);
	_cbReactPrivate = new QCheckBox(QStringLiteral("Реакции в личных чатах"), gbAChat);

	auto *rRow = new QHBoxLayout();
	rRow->addWidget(_cbReactChannels);
	rRow->addWidget(_cbReactGroups);
	rRow->addWidget(_cbReactPrivate);
	cf->addRow(rRow);
	cf->addRow(_cbSemiTransDeleted);
	cf->addRow(_cbReplaceMarksIcons);
	cf->addRow(_cbSimpleQuotes);
	cf->addRow(_cbRemoveMsgTail);
	cf->addRow(_cbHideFastShare);
	cf->addRow(_cbOnlyAddedEmojis);
	cf->addRow(_cbUnlimitedRecent);
	cf->addRow(_cbQuickAdmin);
	cf->addRow(_cbDisableGreeting);
	cf->addRow(_cbMessageShot);
	chl->addWidget(gbAChat);
	chl->addStretch(1);

	// Subtab 3: Appearance & Context Menu
	auto *tApp = new QWidget(this);
	auto *al = new QVBoxLayout(tApp);
	al->setContentsMargins(6, 6, 6, 6);
	al->setSpacing(6);

	auto *gbAApp = new QGroupBox(QStringLiteral("Оформление, трей и режим стримера"), tApp);
	auto *apf = new QFormLayout(gbAApp);
	apf->setSpacing(4);
	_spnAvatarCorners = new QSpinBox(gbAApp);
	_spnAvatarCorners->setRange(0, 22);
	_edMonoFont = new QLineEdit(gbAApp);
	_edMonoFont->setPlaceholderText(QStringLiteral("По умолчанию"));
	apf->addRow(QStringLiteral("Скругление углов аватарок:"), _spnAvatarCorners);
	apf->addRow(QStringLiteral("Моноширинный шрифт:"), _edMonoFont);

	_cbSingleCornerRad = new QCheckBox(QStringLiteral("Единый радиус углов (аватарки и интерфейс)"), gbAApp);
	_cbMaterialSwitches = new QCheckBox(QStringLiteral("Material-переключатели"), gbAApp);
	_cbDisableCustomBg = new QCheckBox(QStringLiteral("Отключить кастомные фоны чатов"), gbAApp);
	_cbHidePremiumStatus = new QCheckBox(QStringLiteral("Скрыть премиум-статусы"), gbAApp);
	_cbHideNotifyBadge = new QCheckBox(QStringLiteral("Скрыть бейдж уведомлений на иконке"), gbAApp);
	_cbHideNotifyCounters = new QCheckBox(QStringLiteral("Скрыть счётчики уведомлений у папок"), gbAApp);
	_cbHideAllChats = new QCheckBox(QStringLiteral("Скрыть вкладку «Все чаты»"), gbAApp);
	_cbGhostInTray = new QCheckBox(QStringLiteral("Переключатель Ghost Mode в трее"), gbAApp);
	_cbStreamerInTray = new QCheckBox(QStringLiteral("Переключатель режима стримера в трее"), gbAApp);
	_cbStreamerMode = new QCheckBox(QStringLiteral("Режим стримера (скрывать личные данные)"), gbAApp);
	apf->addRow(_cbSingleCornerRad);
	apf->addRow(_cbMaterialSwitches);
	apf->addRow(_cbDisableCustomBg);
	apf->addRow(_cbHidePremiumStatus);
	apf->addRow(_cbHideNotifyBadge);
	apf->addRow(_cbHideNotifyCounters);
	apf->addRow(_cbHideAllChats);
	apf->addRow(_cbGhostInTray);
	apf->addRow(_cbStreamerInTray);
	apf->addRow(_cbStreamerMode);
	al->addWidget(gbAApp);

	auto *gbCtx = new QGroupBox(QStringLiteral("Пункты контекстного меню сообщений"), tApp);
	auto *cxg = new QGridLayout(gbCtx);
	_cmbCtxReactions = makeCtxVisibilityCombo(gbCtx);
	_cmbCtxViews = makeCtxVisibilityCombo(gbCtx);
	_cmbCtxHideMsg = makeCtxVisibilityCombo(gbCtx);
	_cmbCtxUserMsgs = makeCtxVisibilityCombo(gbCtx);
	_cmbCtxDetails = makeCtxVisibilityCombo(gbCtx);
	_cmbCtxRepeat = makeCtxVisibilityCombo(gbCtx);
	_cmbCtxAddFilter = makeCtxVisibilityCombo(gbCtx);
	cxg->addWidget(new QLabel(QStringLiteral("Реакции:"), gbCtx), 0, 0);
	cxg->addWidget(_cmbCtxReactions, 0, 1);
	cxg->addWidget(new QLabel(QStringLiteral("Просмотры:"), gbCtx), 0, 2);
	cxg->addWidget(_cmbCtxViews, 0, 3);
	cxg->addWidget(new QLabel(QStringLiteral("Скрыть:"), gbCtx), 1, 0);
	cxg->addWidget(_cmbCtxHideMsg, 1, 1);
	cxg->addWidget(new QLabel(QStringLiteral("Сообщения юзера:"), gbCtx), 1, 2);
	cxg->addWidget(_cmbCtxUserMsgs, 1, 3);
	cxg->addWidget(new QLabel(QStringLiteral("Детали:"), gbCtx), 2, 0);
	cxg->addWidget(_cmbCtxDetails, 2, 1);
	cxg->addWidget(new QLabel(QStringLiteral("Повторить:"), gbCtx), 2, 2);
	cxg->addWidget(_cmbCtxRepeat, 2, 3);
	cxg->addWidget(new QLabel(QStringLiteral("Добавить фильтр:"), gbCtx), 3, 0);
	cxg->addWidget(_cmbCtxAddFilter, 3, 1);
	al->addWidget(gbCtx);
	al->addStretch(1);

	// Subtab 4: Filters & Other
	auto *tFlt = new QWidget(this);
	auto *fl = new QVBoxLayout(tFlt);
	fl->setContentsMargins(6, 6, 6, 6);
	fl->setSpacing(6);

	auto *gbFlt = new QGroupBox(QStringLiteral("Regex-фильтры сообщений"), tFlt);
	auto *ff = new QVBoxLayout(gbFlt);
	_cbFiltersEnabled = new QCheckBox(QStringLiteral("Включить Regex-фильтры сообщений"), gbFlt);
	_cbFiltersInChats = new QCheckBox(QStringLiteral("Применять общие фильтры внутри чатов"), gbFlt);
	_cbHideBlocked = new QCheckBox(QStringLiteral("Скрывать сообщения от заблокированных пользователей"), gbFlt);
	ff->addWidget(_cbFiltersEnabled);
	ff->addWidget(_cbFiltersInChats);
	ff->addWidget(_cbHideBlocked);

	_listRegexFilters = new QListWidget(gbFlt);
	_listRegexFilters->setFixedHeight(100);
	ff->addWidget(_listRegexFilters);

	auto *addRxRow = new QHBoxLayout();
	_edNewRegex = new QLineEdit(gbFlt);
	_edNewRegex->setPlaceholderText(QStringLiteral("Регулярное выражение (например: спам|казино)"));
	_cbNewRegexCaseIns = new QCheckBox(QStringLiteral("Без регистра"), gbFlt);
	_cbNewRegexCaseIns->setChecked(true);
	_cbNewRegexReversed = new QCheckBox(QStringLiteral("Инверт."), gbFlt);
	auto *btnAddRx = new QipActionButton(QStringLiteral("Добавить"), gbFlt);
	connect(btnAddRx, &QPushButton::clicked, this, [this] {
		if (_backend && !_edNewRegex->text().trimmed().isEmpty()) {
			_backend->addAyuRegexFilter(_edNewRegex->text().trimmed(), _cbNewRegexCaseIns->isChecked(), _cbNewRegexReversed->isChecked());
			_edNewRegex->clear();
		}
	});
	addRxRow->addWidget(_edNewRegex, 1);
	addRxRow->addWidget(_cbNewRegexCaseIns);
	addRxRow->addWidget(_cbNewRegexReversed);
	addRxRow->addWidget(btnAddRx);
	ff->addLayout(addRxRow);

	auto *rxBtns = new QHBoxLayout();
	auto *btnToggleRx = new QipActionButton(QStringLiteral("Вкл/выкл выбранный"), gbFlt);
	connect(btnToggleRx, &QPushButton::clicked, this, [this] {
		const int row = _listRegexFilters->currentRow();
		if (_backend && row >= 0 && row < _regexFilters.size()) {
			_backend->toggleAyuRegexFilter(_regexFilters[row].idHex, !_regexFilters[row].enabled);
		}
	});
	auto *btnDelRx = new QipActionButton(QStringLiteral("Удалить"), gbFlt);
	connect(btnDelRx, &QPushButton::clicked, this, [this] {
		const int row = _listRegexFilters->currentRow();
		if (_backend && row >= 0 && row < _regexFilters.size()) {
			_backend->deleteAyuRegexFilter(_regexFilters[row].idHex);
		}
	});
	auto *btnClrRx = new QipActionButton(QStringLiteral("Очистить все"), gbFlt);
	connect(btnClrRx, &QPushButton::clicked, this, [this] {
		if (_backend) _backend->clearAyuRegexFilters();
	});
	rxBtns->addWidget(btnToggleRx);
	rxBtns->addWidget(btnDelRx);
	rxBtns->addWidget(btnClrRx);
	rxBtns->addStretch(1);
	ff->addLayout(rxBtns);
	fl->addWidget(gbFlt);

	auto *gbOther = new QGroupBox(QStringLiteral("Прочее (AyuGram)"), tFlt);
	auto *ol = new QVBoxLayout(gbOther);
	_cbCrashReporting = new QCheckBox(QStringLiteral("Отправлять отчёты о сбоях (Crash Reporting)"), gbOther);
	ol->addWidget(_cbCrashReporting);
	auto *othBtns = new QHBoxLayout();
	auto *btnUrl = new QipActionButton(QStringLiteral("Зарегистрировать tg://"), gbOther);
	connect(btnUrl, &QPushButton::clicked, this, [this] {
		if (_backend) _backend->registerUrlScheme();
	});
	auto *btnResetAyu = new QipActionButton(QStringLiteral("Сбросить настройки AyuGram"), gbOther);
	connect(btnResetAyu, &QPushButton::clicked, this, [this] {
		if (QMessageBox::question(this, QStringLiteral("Сброс AyuGram"), QStringLiteral("Сбросить все настройки AyuGram к значениям по умолчанию?")) == QMessageBox::Yes) {
			if (_backend) {
				_backend->resetAyuSettings();
				SettingsSnapshot refreshed = snapshot();
				_backend->populateCoreSettings(refreshed);
				loadFromSnapshot(refreshed);
			}
		}
	});
	othBtns->addWidget(btnUrl);
	othBtns->addWidget(btnResetAyu);
	othBtns->addStretch(1);
	ol->addLayout(othBtns);
	fl->addWidget(gbOther);
	fl->addStretch(1);

	_tabsAyuGram->addTab(wrapScrollable(tGhost), QStringLiteral("Ghost и Шпион"));
	_tabsAyuGram->addTab(wrapScrollable(tGen), QStringLiteral("Общие и WebView"));
	_tabsAyuGram->addTab(wrapScrollable(tChats), QStringLiteral("Чаты"));
	_tabsAyuGram->addTab(wrapScrollable(tApp), QStringLiteral("Оформление"));
	_tabsAyuGram->addTab(wrapScrollable(tFlt), QStringLiteral("Фильтры и прочее"));
	return _tabsAyuGram;
}

void PreferencesDialog::refreshRegexFiltersList() {
	if (!_listRegexFilters) return;
	_regexFilters = _backend ? _backend->ayuRegexFilters() : QVector<RegexFilterItem>{};
	_listRegexFilters->clear();
	if (_regexFilters.isEmpty()) {
		_listRegexFilters->addItem(QStringLiteral("(Фильтры не добавлены)"));
		return;
	}
	for (const auto &f : _regexFilters) {
		const QString st = f.enabled ? QStringLiteral("[ВКЛ]") : QStringLiteral("[ВЫКЛ]");
		QString flags;
		if (f.caseInsensitive) flags += QStringLiteral("i");
		if (f.reversed) flags += QStringLiteral("!");
		_listRegexFilters->addItem(QStringLiteral("%1 /%2/%3").arg(st, f.pattern, flags));
	}
}

// ===== 9. 2kGram Preferences (dedicated Tab for ALL unique 2kGram features) =====
QWidget *PreferencesDialog::buildGram2kPage() {
	_tabsGram2k = new QTabWidget(this);

	// Subtab 0: Kolobok Smilies & QIP 2010 Sounds
	auto *tPacks = new QWidget(this);
	auto *pl = new QVBoxLayout(tPacks);
	pl->setContentsMargins(6, 6, 6, 6);
	pl->setSpacing(6);

	auto *gbSm = new QGroupBox(QStringLiteral("Анимированные смайлы Kolobok и паки"), tPacks);
	auto *sml = new QVBoxLayout(gbSm);
	sml->setSpacing(5);
	_cbConvertSmiliesOnSend = new QCheckBox(QStringLiteral("Конвертировать коды QIP (:-), *THUMBS UP*) в Unicode-эмодзи при отправке"), gbSm);
	_cbRenderEmojiAsKolobok = new QCheckBox(QStringLiteral("Отображать входящие Unicode-эмодзи как анимированных колобков"), gbSm);
	sml->addWidget(_cbConvertSmiliesOnSend);
	sml->addWidget(_cbRenderEmojiAsKolobok);

	auto *btnPackSetup = new QipActionButton(QStringLiteral("Скачать / настроить пак колобков и звуков QIP 2010..."), gbSm);
	btnPackSetup->setIcon(Theme::icon(Theme::IconId::Smiley));
	connect(btnPackSetup, &QPushButton::clicked, this, &PreferencesDialog::packSetupRequested);
	sml->addWidget(btnPackSetup, 0, Qt::AlignLeft);
	pl->addWidget(gbSm);

	auto *gbSnd = new QGroupBox(QStringLiteral("Звуковые события QIP 2010 / ICQ"), tPacks);
	auto *sl = new QVBoxLayout(gbSnd);
	sl->setSpacing(5);
	_cbPlaySounds = new QCheckBox(QStringLiteral("Включить звуки событий 2kGram (общий выключатель)"), gbSnd);
	sl->addWidget(_cbPlaySounds);

	auto addSoundRow = [&](QCheckBox *&cb, const QString &label, SoundEvent ev) {
		auto *row = new QHBoxLayout();
		row->setContentsMargins(16, 0, 0, 0);
		cb = new QCheckBox(label, gbSnd);
		auto *btnPlay = new QipActionButton(QStringLiteral("▶"), gbSnd);
		btnPlay->setFixedSize(26, 20);
		btnPlay->setToolTip(QStringLiteral("Прослушать звук"));
		connect(btnPlay, &QPushButton::clicked, this, [this, ev] {
			if (ev == SoundEvent::IncomingMessage) {
				Q_EMIT previewIncomingVariantRequested(_rbIncomingUhOh && _rbIncomingUhOh->isChecked());
			} else {
				Q_EMIT previewSoundRequested(ev);
			}
		});
		row->addWidget(cb, 1);
		row->addWidget(btnPlay);
		sl->addLayout(row);
	};

	addSoundRow(_cbSoundIncoming, QStringLiteral("Входящее сообщение"), SoundEvent::IncomingMessage);
	auto *variantRow = new QHBoxLayout();
	variantRow->setContentsMargins(34, 0, 0, 2);
	variantRow->setSpacing(12);
	_rbIncomingUhOh = new QRadioButton(QStringLiteral("«Uh-oh!» ICQ (sndUhOh)"), gbSnd);
	_rbIncomingQip = new QRadioButton(QStringLiteral("QIP 2010 (sndIncMsg)"), gbSnd);
	connect(_rbIncomingUhOh, &QRadioButton::clicked, this, [this] {
		Q_EMIT previewIncomingVariantRequested(true);
	});
	connect(_rbIncomingQip, &QRadioButton::clicked, this, [this] {
		Q_EMIT previewIncomingVariantRequested(false);
	});
	variantRow->addWidget(_rbIncomingUhOh);
	variantRow->addWidget(_rbIncomingQip);
	variantRow->addStretch(1);
	sl->addLayout(variantRow);

	auto *muteActiveRow = new QHBoxLayout();
	muteActiveRow->setContentsMargins(34, 0, 0, 2);
	_cbSoundMuteActiveChat = new QCheckBox(
		QStringLiteral("Не воспроизводить звук нового сообщения, если окно этого чата активно"),
		gbSnd);
	muteActiveRow->addWidget(_cbSoundMuteActiveChat);
	muteActiveRow->addStretch(1);
	sl->addLayout(muteActiveRow);

	addSoundRow(_cbSoundOutgoing, QStringLiteral("Исходящее сообщение (sndMsgSent)"), SoundEvent::OutgoingMessage);
	addSoundRow(_cbSoundOnline, QStringLiteral("Контакт вошёл в сеть (sndOnline)"), SoundEvent::ContactOnline);
	addSoundRow(_cbSoundStartup, QStringLiteral("Запуск и подключение (sndStartup)"), SoundEvent::Startup);
	pl->addWidget(gbSnd);
	pl->addStretch(1);

	// Subtab 1: Windows & QIP Interface
	auto *tUi = new QWidget(this);
	auto *ul = new QVBoxLayout(tUi);
	ul->setContentsMargins(6, 6, 6, 6);
	ul->setSpacing(6);

	auto *gbWin = new QGroupBox(QStringLiteral("Окна сообщений, ввод и уведомления QIP"), tUi);
	auto *wf = new QFormLayout(gbWin);
	wf->setSpacing(5);
	_cmbChatMode = new QComboBox(gbWin);
	_cmbChatMode->addItem(QStringLiteral("Общее окно с вкладками (по умолчанию)"), static_cast<int>(ChatWindowMode::Tabbed));
	_cmbChatMode->addItem(QStringLiteral("Отдельные окна для каждого диалога"), static_cast<int>(ChatWindowMode::Separate));
	wf->addRow(QStringLiteral("Режим окон чата:"), _cmbChatMode);

	_cbCompactMode = new QCheckBox(QStringLiteral("Открывать чаты в компактном режиме (без шапки и нижней панели)"), gbWin);
	_cbSendOnEnter = new QCheckBox(QStringLiteral("Отправлять сообщение по Ctrl+Enter (классика; по умолчанию — Enter)"), gbWin);
	_cbShowPopups = new QCheckBox(QStringLiteral("Показывать всплывающие QIP-тосты (салатово-жёлтое окно)"), gbWin);
	_spnPopupSec = new QSpinBox(gbWin);
	_spnPopupSec->setRange(1, 30);
	_spnPopupSec->setSuffix(QStringLiteral(" сек"));
	_cbFlashUnread = new QCheckBox(QStringLiteral("Мигать иконкой конверта у непрочитанных контактов"), gbWin);
	_cbHideNative = new QCheckBox(QStringLiteral("Полностью скрывать оригинальное окно Telegram (Hidden Host)"), gbWin);
	wf->addRow(_cbCompactMode);
	wf->addRow(_cbSendOnEnter);
	wf->addRow(_cbShowPopups);
	wf->addRow(QStringLiteral("Длительность QIP-тоста:"), _spnPopupSec);
	wf->addRow(_cbFlashUnread);
	wf->addRow(_cbHideNative);
	ul->addWidget(gbWin);

	auto *gbCl = new QGroupBox(QStringLiteral("Список контактов и скин QIP 2005"), tUi);
	auto *clf = new QFormLayout(gbCl);
	clf->setSpacing(5);
	_cbShowOffline = new QCheckBox(QStringLiteral("Показывать контакты не в сети (Offline)"), gbCl);
	_cbShowGroups = new QCheckBox(QStringLiteral("Группировать контакты по группам / папкам"), gbCl);
	_cbShowCounters = new QCheckBox(QStringLiteral("Показывать счётчик онлайн в заголовке группы (3/4)"), gbCl);
	_cbSortRecent = new QCheckBox(QStringLiteral("Сортировать внутри групп по последнему сообщению"), gbCl);
	clf->addRow(_cbShowOffline);
	clf->addRow(_cbShowGroups);
	clf->addRow(_cbShowCounters);
	clf->addRow(_cbSortRecent);

	auto *skinRow = new QHBoxLayout();
	_edSkinPath = new QLineEdit(gbCl);
	_edSkinPath->setPlaceholderText(QStringLiteral("По умолчанию (встроенный скин QIP 2005)"));
	auto *btnBrowseSkin = new QipActionButton(QStringLiteral("Обзор..."), gbCl);
	btnBrowseSkin->setFixedWidth(74);
	connect(btnBrowseSkin, &QPushButton::clicked, this, [this] {
		const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("Выберите папку скина QIP 2005"), _edSkinPath->text());
		if (!dir.isEmpty()) _edSkinPath->setText(dir);
	});
	skinRow->addWidget(_edSkinPath, 1);
	skinRow->addWidget(btnBrowseSkin);
	clf->addRow(QStringLiteral("Папка скина QIP:"), skinRow);

	_spnFontSize = new QSpinBox(gbCl);
	_spnFontSize->setRange(7, 13);
	_spnFontSize->setSuffix(QStringLiteral(" pt"));
	clf->addRow(QStringLiteral("Размер шрифта (Tahoma):"), _spnFontSize);

	_cbForceLightTitle = new QCheckBox(QStringLiteral("Принудительно светлая рамка окна (Windows 11)"), gbCl);
	_cbShowReactions = new QCheckBox(QStringLiteral("Показывать плашки реакций под сообщениями"), gbCl);
	clf->addRow(_cbForceLightTitle);
	clf->addRow(_cbShowReactions);
	ul->addWidget(gbCl);
	ul->addStretch(1);

	// Subtab 2: Updates
	auto *tUpd = new QWidget(this);
	auto *upLay = new QVBoxLayout(tUpd);
	upLay->setContentsMargins(6, 6, 6, 6);
	upLay->setSpacing(6);

	auto *gbUpd = new QGroupBox(QStringLiteral("Обновления 2kGram (GitHub Releases)"), tUpd);
	auto *uf = new QVBoxLayout(gbUpd);
	uf->setSpacing(6);
	auto *verLbl = new QLabel(
		QStringLiteral("<b>2kGram v%1</b> — классическая оболочка QIP 2010 поверх ядра AyuGramDesktop.")
			.arg(QString::fromLatin1(kAppVersion)),
		gbUpd);
	verLbl->setWordWrap(true);
	uf->addWidget(verLbl);

	_cbAutoCheckUpdates = new QCheckBox(QStringLiteral("Автоматически проверять обновления 2kGram на GitHub (раз в 12 часов)"), gbUpd);
	uf->addWidget(_cbAutoCheckUpdates);

	auto *feedRow = new QHBoxLayout();
	feedRow->addWidget(new QLabel(QStringLiteral("URL фида обновлений (опц.):"), gbUpd));
	_edUpdateFeedUrl = new QLineEdit(gbUpd);
	_edUpdateFeedUrl->setPlaceholderText(QString::fromLatin1(kDefaultUpdateFeedUrl));
	feedRow->addWidget(_edUpdateFeedUrl, 1);
	uf->addLayout(feedRow);

	auto *btnUpdNow = new QipActionButton(QStringLiteral("Проверить обновления 2kGram сейчас..."), gbUpd);
	btnUpdNow->setIcon(Theme::icon(Theme::IconId::AppLogo));
	connect(btnUpdNow, &QPushButton::clicked, this, &PreferencesDialog::checkUpdatesRequested);
	uf->addWidget(btnUpdNow, 0, Qt::AlignLeft);
	upLay->addWidget(gbUpd);
	upLay->addStretch(1);

	_tabsGram2k->addTab(wrapScrollable(tPacks), QStringLiteral("Смайлы и звуки"));
	_tabsGram2k->addTab(wrapScrollable(tUi), QStringLiteral("Окна и QIP-интерфейс"));
	_tabsGram2k->addTab(wrapScrollable(tUpd), QStringLiteral("Обновления"));
	return _tabsGram2k;
}

void PreferencesDialog::selectSection(int index, int subTabIndex) {
	if (index >= 0 && index < _nav->count()) {
		_nav->setCurrentRow(index);
	}
	if (subTabIndex >= 0) {
		QTabWidget *tw = nullptr;
		if (index == SecPrivacy) tw = _tabsPrivacy;
		else if (index == SecChatsMedia) tw = _tabsChatsMedia;
		else if (index == SecAdvanced) tw = _tabsAdvanced;
		else if (index == SecAyuGram) tw = _tabsAyuGram;
		else if (index == SecGram2k) tw = _tabsGram2k;
		if (tw && subTabIndex < tw->count()) {
			tw->setCurrentIndex(subTabIndex);
		}
	}
}

void PreferencesDialog::loadFromSnapshot(const SettingsSnapshot &s) {
	// Telegram Notifications
	_cbTgDesktopNotify->setChecked(s.tgDesktopNotify);
	_cbTgSoundNotify->setChecked(s.tgSoundNotify);
	_cbTgFlashBounce->setChecked(s.tgFlashBounceNotify);
	setComboByData(_cmbTgNotifyView, s.tgNotifyView, 0);
	_cbTgIncludeMuted->setChecked(s.tgIncludeMutedCounter);
	_cbTgIncludeMutedFolders->setChecked(s.tgIncludeMutedCounterFolders);
	_cbTgCountMessages->setChecked(s.tgCountUnreadMessages);
	_cbTgNotifyPinned->setChecked(s.tgNotifyAboutPinned);
	_cbTgNotifyPrivate->setChecked(s.tgNotifyPrivate);
	_cbTgNotifyGroups->setChecked(s.tgNotifyGroups);
	_cbTgNotifyChannels->setChecked(s.tgNotifyChannels);

	// Telegram Chats, Media & Storage
	_cbTgLargeEmoji->setChecked(s.tgLargeEmoji);
	_cbTgReplaceEmoji->setChecked(s.tgReplaceEmoji);
	_cbTgSpellchecker->setChecked(s.tgSpellchecker);
	_cbTgAutoDownloadDict->setChecked(s.tgAutoDownloadDictionaries);
	_cbTgAutoPlayGif->setChecked(s.tgAutoPlayGif);
	_cbTgAutoPlayVideo->setChecked(s.tgAutoPlayVideo);
	_cbTgAskDownloadPath->setChecked(s.tgAskDownloadPath);
	_edTgDownloadPath->setText(s.tgDownloadPath);
	_cbAdPhotoPriv->setChecked(s.tgAutoDownloadPhotoPrivate);
	_cbAdPhotoGrp->setChecked(s.tgAutoDownloadPhotoGroups);
	_cbAdPhotoCh->setChecked(s.tgAutoDownloadPhotoChannels);
	_cbAdFilePriv->setChecked(s.tgAutoDownloadFilePrivate);
	_cbAdFileGrp->setChecked(s.tgAutoDownloadFileGroups);
	_cbAdFileCh->setChecked(s.tgAutoDownloadFileChannels);

	// Telegram Calls
	setComboByData(_cmbPlaybackDev, s.tgPlaybackDeviceId, 0);
	setComboByData(_cmbCaptureDev, s.tgCaptureDeviceId, 0);
	setComboByData(_cmbCameraDev, s.tgCameraDeviceId, 0);
	_spnCallOutVol->setValue(qBound(0, s.tgCallOutputVolume, 200));
	_spnCallInVol->setValue(qBound(0, s.tgCallInputVolume, 200));
	_cbCallDucking->setChecked(s.tgCallAudioDucking);

	// Telegram Advanced & Proxy
	setComboByData(_cmbProxyMode, s.tgProxyMode, 1);
	_cbTryIPv6->setChecked(s.tgTryIPv6);
	_cbProxyForCalls->setChecked(s.tgUseProxyForCalls);
	_cmbNewProxyType->setCurrentIndex(qBound(0, s.proxyType, 2));
	_edNewProxyHost->setText(s.proxyHost);
	_spnNewProxyPort->setValue(qBound(1, s.proxyPort, 65535));
	_edNewProxyUser->setText(s.proxyUser);
	_edNewProxyPass->setText(s.proxyPassword);
	_cbAutostart->setChecked(s.autostart);
	setComboByData(_cmbWorkMode, s.tgWorkMode, 0);
	_cbHwAccelVideo->setChecked(s.tgHardwareAcceleratedVideo);
	_cbPowerSaving->setChecked(s.tgPowerSavingEnabled);
	_lblLanguage->setText(QStringLiteral("Текущий язык: <b>%1</b>").arg(s.tgLanguageName.toHtmlEscaped()));

	// AyuGram Preferences
	_cbAyuGlobalGhost->setChecked(s.useGlobalGhostMode);
	_cbGhostActive->setChecked(s.ghostModeActive);
	_cbSendReadMsg->setChecked(!s.sendReadMessages);
	_cbSendReadStories->setChecked(!s.sendReadStories);
	_cbSendOnline->setChecked(!s.sendOnlinePackets);
	_cbSendTyping->setChecked(!s.sendUploadProgress);
	_cbSendOfflineAfter->setChecked(s.sendOfflineAfterOnline);
	_cbMarkReadAfterAction->setChecked(s.markReadAfterAction);
	_cbUseScheduled->setChecked(s.useScheduledMessages);
	_cmbSendWithoutSound->setCurrentIndex(qBound(0, s.sendWithoutSoundMode, 2));
	_cbSuggestGhostStory->setChecked(s.suggestGhostBeforeStory);
	_cbSaveDeleted->setChecked(s.saveDeletedMessages);
	_cbSaveHistory->setChecked(s.saveMessagesHistory);
	_cbSaveForBots->setChecked(s.saveForBots);
	_cbLocalPremium->setChecked(s.localPremium);
	_cbDisableAds->setChecked(s.disableAds);

	_cmbTransProvider->setCurrentIndex(qBound(0, s.translationProvider, 3));
	_cmbPeerIdMode->setCurrentIndex(qBound(0, s.showPeerIdMode, 2));
	_cbDisableStories->setChecked(s.disableStories);
	_cbDisableLinkWarn->setChecked(s.disableOpenLinkWarning);
	_cbCollapseSimilar->setChecked(s.collapseSimilarChannels);
	_cbHideSimilar->setChecked(s.hideSimilarChannels);
	_cbNoNotifyDelay->setChecked(s.disableNotificationsDelay);
	_cbFilterZalgo->setChecked(s.filterZalgo);
	_cbImproveLinkPrev->setChecked(s.improveLinkPreviews);
	_cbShowSeconds->setChecked(s.showSeconds);
	_cbConfirmSticker->setChecked(s.stickerConfirmation);
	_cbConfirmGif->setChecked(s.gifConfirmation);
	_cbConfirmVoice->setChecked(s.voiceConfirmation);
	_cbConfirmRound->setChecked(s.roundConfirmation);
	_cbSpoofWebview->setChecked(s.spoofWebviewAsAndroid);
	_cbWebviewHeight->setChecked(s.increaseWebviewHeight);
	_cbWebviewWidth->setChecked(s.increaseWebviewWidth);

	_cbOnlyAddedEmojis->setChecked(s.showOnlyAddedEmojis);
	_cbUnlimitedRecent->setChecked(s.unlimitedRecentStickers);
	_cbReactChannels->setChecked(s.showChannelReactions);
	_cbReactGroups->setChecked(s.showGroupReactions);
	_cbReactPrivate->setChecked(s.showPrivateReactions);
	_cmbChannelBottom->setCurrentIndex(qBound(0, s.channelBottomButton, 2));
	_cbQuickAdmin->setChecked(s.quickAdminShortcuts);
	_cbDisableGreeting->setChecked(s.disableGreetingSticker);
	_cbMessageShot->setChecked(s.showMessageShot);
	_cbReplaceMarksIcons->setChecked(s.replaceBottomInfoWithIcons);
	_edDeletedMark->setText(s.deletedMark);
	_edEditedMark->setText(s.editedMark);
	_cbRemoveMsgTail->setChecked(s.removeMessageTail);
	_cbHideFastShare->setChecked(s.hideFastShare);
	_cbSimpleQuotes->setChecked(s.simpleQuotes);
	_cbSemiTransDeleted->setChecked(s.semiTransparentDeleted);
	_spnBubbleRadius->setValue(qBound(0, s.messageBubbleRadius, 30));
	_spnWideMult->setValue(qBound(1.0, s.wideMultiplier, 3.0));

	_cbHideNotifyBadge->setChecked(s.hideNotificationBadge);
	_cbHideNotifyCounters->setChecked(s.hideNotificationCounters);
	_cbHideAllChats->setChecked(s.hideAllChatsFolder);
	_spnAvatarCorners->setValue(qBound(0, s.avatarCorners, 22));
	_cbSingleCornerRad->setChecked(s.singleCornerRadius);
	_cbMaterialSwitches->setChecked(s.materialSwitches);
	_cbDisableCustomBg->setChecked(s.disableCustomBackgrounds);
	_cbHidePremiumStatus->setChecked(s.hidePremiumStatuses);
	_edMonoFont->setText(s.monoFont);
	_cbGhostInTray->setChecked(s.showGhostToggleInTray);
	_cbStreamerInTray->setChecked(s.showStreamerToggleInTray);
	_cbStreamerMode->setChecked(s.streamerMode);
	setComboByData(_cmbCtxReactions, s.ctxReactions, 1);
	setComboByData(_cmbCtxViews, s.ctxViews, 1);
	setComboByData(_cmbCtxHideMsg, s.ctxHideMessage, 1);
	setComboByData(_cmbCtxUserMsgs, s.ctxUserMessages, 1);
	setComboByData(_cmbCtxDetails, s.ctxMessageDetails, 1);
	setComboByData(_cmbCtxRepeat, s.ctxRepeatMessage, 0);
	setComboByData(_cmbCtxAddFilter, s.ctxAddFilter, 1);

	_cbFiltersEnabled->setChecked(s.filtersEnabled);
	_cbFiltersInChats->setChecked(s.filtersEnabledInChats);
	_cbHideBlocked->setChecked(s.hideFromBlocked);
	_cbCrashReporting->setChecked(s.crashReporting);

	// 2kGram Preferences
	_cbConvertSmiliesOnSend->setChecked(s.convertSmiliesToEmojiOnSend);
	_cbRenderEmojiAsKolobok->setChecked(s.renderEmojiAsKoloboks);
	_cbPlaySounds->setChecked(s.playSounds);
	_cbSoundIncoming->setChecked(s.soundIncoming);
	_rbIncomingUhOh->setChecked(s.soundUseUhOh);
	_rbIncomingQip->setChecked(!s.soundUseUhOh);
	_cbSoundMuteActiveChat->setChecked(s.soundMuteInActiveChat);
	_cbSoundOutgoing->setChecked(s.soundOutgoing);
	_cbSoundOnline->setChecked(s.soundOnline);
	_cbSoundStartup->setChecked(s.soundStartup);

	_cmbChatMode->setCurrentIndex(s.defaultChatMode == ChatWindowMode::Separate ? 1 : 0);
	_cbCompactMode->setChecked(s.compactMode);
	_cbSendOnEnter->setChecked(!s.sendOnEnter);
	_cbShowPopups->setChecked(s.showPopups);
	_spnPopupSec->setValue(qBound(1, s.popupDurationSec, 30));
	_cbFlashUnread->setChecked(s.flashUnread);
	_cbHideNative->setChecked(s.hideNativeHost);
	_cbShowOffline->setChecked(s.showOfflineContacts);
	_cbShowGroups->setChecked(s.showGroups);
	_cbShowCounters->setChecked(s.showOnlineCounters);
	_cbSortRecent->setChecked(s.sortByRecent);
	_edSkinPath->setText(s.skinPath);
	_spnFontSize->setValue(qBound(7, s.contactFontSize, 13));
	_cbForceLightTitle->setChecked(s.forceLightTitleBar);
	_cbShowReactions->setChecked(s.showReactions);

	_cbAutoCheckUpdates->setChecked(s.autoCheckUpdates);
	_edUpdateFeedUrl->setText(s.updateFeedUrl);
}

SettingsSnapshot PreferencesDialog::snapshot() const {
	SettingsSnapshot s = _initial;

	// Telegram Notifications
	s.tgDesktopNotify = _cbTgDesktopNotify->isChecked();
	s.tgSoundNotify = _cbTgSoundNotify->isChecked();
	s.tgFlashBounceNotify = _cbTgFlashBounce->isChecked();
	s.tgNotifyView = _cmbTgNotifyView->currentData().toInt();
	s.tgIncludeMutedCounter = _cbTgIncludeMuted->isChecked();
	s.tgIncludeMutedCounterFolders = _cbTgIncludeMutedFolders->isChecked();
	s.tgCountUnreadMessages = _cbTgCountMessages->isChecked();
	s.tgNotifyAboutPinned = _cbTgNotifyPinned->isChecked();
	s.tgNotifyPrivate = _cbTgNotifyPrivate->isChecked();
	s.tgNotifyGroups = _cbTgNotifyGroups->isChecked();
	s.tgNotifyChannels = _cbTgNotifyChannels->isChecked();

	// Telegram Chats, Media & Storage
	s.tgLargeEmoji = _cbTgLargeEmoji->isChecked();
	s.tgReplaceEmoji = _cbTgReplaceEmoji->isChecked();
	s.tgSpellchecker = _cbTgSpellchecker->isChecked();
	s.tgAutoDownloadDictionaries = _cbTgAutoDownloadDict->isChecked();
	s.tgAutoPlayGif = _cbTgAutoPlayGif->isChecked();
	s.tgAutoPlayVideo = _cbTgAutoPlayVideo->isChecked();
	s.tgAskDownloadPath = _cbTgAskDownloadPath->isChecked();
	s.tgDownloadPath = _edTgDownloadPath->text().trimmed();
	s.tgAutoDownloadPhotoPrivate = _cbAdPhotoPriv->isChecked();
	s.tgAutoDownloadPhotoGroups = _cbAdPhotoGrp->isChecked();
	s.tgAutoDownloadPhotoChannels = _cbAdPhotoCh->isChecked();
	s.tgAutoDownloadFilePrivate = _cbAdFilePriv->isChecked();
	s.tgAutoDownloadFileGroups = _cbAdFileGrp->isChecked();
	s.tgAutoDownloadFileChannels = _cbAdFileCh->isChecked();

	// Telegram Calls
	s.tgPlaybackDeviceId = _cmbPlaybackDev->currentData().toString();
	s.tgCaptureDeviceId = _cmbCaptureDev->currentData().toString();
	s.tgCameraDeviceId = _cmbCameraDev->currentData().toString();
	s.tgCallOutputVolume = _spnCallOutVol->value();
	s.tgCallInputVolume = _spnCallInVol->value();
	s.tgCallAudioDucking = _cbCallDucking->isChecked();

	// Telegram Advanced & Proxy
	s.tgProxyMode = _cmbProxyMode->currentData().toInt();
	s.tgTryIPv6 = _cbTryIPv6->isChecked();
	s.tgUseProxyForCalls = _cbProxyForCalls->isChecked();
	s.proxyType = _cmbNewProxyType->currentIndex();
	s.proxyHost = _edNewProxyHost->text().trimmed();
	s.proxyPort = _spnNewProxyPort->value();
	s.proxyUser = _edNewProxyUser->text();
	s.proxyPassword = _edNewProxyPass->text();
	s.autostart = _cbAutostart->isChecked();
	s.tgWorkMode = _cmbWorkMode->currentData().toInt();
	s.showTrayIcon = (s.tgWorkMode != 2);
	s.tgHardwareAcceleratedVideo = _cbHwAccelVideo->isChecked();
	s.tgPowerSavingEnabled = _cbPowerSaving->isChecked();

	// AyuGram Preferences
	s.useGlobalGhostMode = _cbAyuGlobalGhost->isChecked();
	s.ghostModeActive = _cbGhostActive->isChecked();
	s.sendReadMessages = !_cbSendReadMsg->isChecked();
	s.sendReadStories = !_cbSendReadStories->isChecked();
	s.sendOnlinePackets = !_cbSendOnline->isChecked();
	s.sendUploadProgress = !_cbSendTyping->isChecked();
	s.sendOfflineAfterOnline = _cbSendOfflineAfter->isChecked();
	s.markReadAfterAction = _cbMarkReadAfterAction->isChecked();
	s.useScheduledMessages = _cbUseScheduled->isChecked();
	s.sendWithoutSoundMode = _cmbSendWithoutSound->currentIndex();
	s.suggestGhostBeforeStory = _cbSuggestGhostStory->isChecked();
	s.saveDeletedMessages = _cbSaveDeleted->isChecked();
	s.saveMessagesHistory = _cbSaveHistory->isChecked();
	s.saveForBots = _cbSaveForBots->isChecked();
	s.localPremium = _cbLocalPremium->isChecked();
	s.disableAds = _cbDisableAds->isChecked();

	s.translationProvider = _cmbTransProvider->currentIndex();
	s.showPeerIdMode = _cmbPeerIdMode->currentIndex();
	s.disableStories = _cbDisableStories->isChecked();
	s.disableOpenLinkWarning = _cbDisableLinkWarn->isChecked();
	s.collapseSimilarChannels = _cbCollapseSimilar->isChecked();
	s.hideSimilarChannels = _cbHideSimilar->isChecked();
	s.disableNotificationsDelay = _cbNoNotifyDelay->isChecked();
	s.filterZalgo = _cbFilterZalgo->isChecked();
	s.improveLinkPreviews = _cbImproveLinkPrev->isChecked();
	s.showSeconds = _cbShowSeconds->isChecked();
	s.stickerConfirmation = _cbConfirmSticker->isChecked();
	s.gifConfirmation = _cbConfirmGif->isChecked();
	s.voiceConfirmation = _cbConfirmVoice->isChecked();
	s.roundConfirmation = _cbConfirmRound->isChecked();
	s.spoofWebviewAsAndroid = _cbSpoofWebview->isChecked();
	s.increaseWebviewHeight = _cbWebviewHeight->isChecked();
	s.increaseWebviewWidth = _cbWebviewWidth->isChecked();

	s.showOnlyAddedEmojis = _cbOnlyAddedEmojis->isChecked();
	s.unlimitedRecentStickers = _cbUnlimitedRecent->isChecked();
	s.showChannelReactions = _cbReactChannels->isChecked();
	s.showGroupReactions = _cbReactGroups->isChecked();
	s.showPrivateReactions = _cbReactPrivate->isChecked();
	s.channelBottomButton = _cmbChannelBottom->currentIndex();
	s.quickAdminShortcuts = _cbQuickAdmin->isChecked();
	s.disableGreetingSticker = _cbDisableGreeting->isChecked();
	s.showMessageShot = _cbMessageShot->isChecked();
	s.replaceBottomInfoWithIcons = _cbReplaceMarksIcons->isChecked();
	s.deletedMark = _edDeletedMark->text();
	s.editedMark = _edEditedMark->text();
	s.removeMessageTail = _cbRemoveMsgTail->isChecked();
	s.hideFastShare = _cbHideFastShare->isChecked();
	s.simpleQuotes = _cbSimpleQuotes->isChecked();
	s.semiTransparentDeleted = _cbSemiTransDeleted->isChecked();
	s.messageBubbleRadius = _spnBubbleRadius->value();
	s.wideMultiplier = _spnWideMult->value();

	s.hideNotificationBadge = _cbHideNotifyBadge->isChecked();
	s.hideNotificationCounters = _cbHideNotifyCounters->isChecked();
	s.hideAllChatsFolder = _cbHideAllChats->isChecked();
	s.avatarCorners = _spnAvatarCorners->value();
	s.singleCornerRadius = _cbSingleCornerRad->isChecked();
	s.materialSwitches = _cbMaterialSwitches->isChecked();
	s.disableCustomBackgrounds = _cbDisableCustomBg->isChecked();
	s.hidePremiumStatuses = _cbHidePremiumStatus->isChecked();
	s.monoFont = _edMonoFont->text().trimmed();
	s.showGhostToggleInTray = _cbGhostInTray->isChecked();
	s.showStreamerToggleInTray = _cbStreamerInTray->isChecked();
	s.streamerMode = _cbStreamerMode->isChecked();
	s.ctxReactions = _cmbCtxReactions->currentData().toInt();
	s.ctxViews = _cmbCtxViews->currentData().toInt();
	s.ctxHideMessage = _cmbCtxHideMsg->currentData().toInt();
	s.ctxUserMessages = _cmbCtxUserMsgs->currentData().toInt();
	s.ctxMessageDetails = _cmbCtxDetails->currentData().toInt();
	s.ctxRepeatMessage = _cmbCtxRepeat->currentData().toInt();
	s.ctxAddFilter = _cmbCtxAddFilter->currentData().toInt();

	s.filtersEnabled = _cbFiltersEnabled->isChecked();
	s.filtersEnabledInChats = _cbFiltersInChats->isChecked();
	s.hideFromBlocked = _cbHideBlocked->isChecked();
	s.crashReporting = _cbCrashReporting->isChecked();

	// 2kGram Preferences
	s.convertSmiliesToEmojiOnSend = _cbConvertSmiliesOnSend->isChecked();
	s.renderEmojiAsKoloboks = _cbRenderEmojiAsKolobok->isChecked();
	s.playSounds = _cbPlaySounds->isChecked();
	s.soundIncoming = _cbSoundIncoming->isChecked();
	s.soundUseUhOh = _rbIncomingUhOh->isChecked();
	s.soundMuteInActiveChat = _cbSoundMuteActiveChat->isChecked();
	s.soundOutgoing = _cbSoundOutgoing->isChecked();
	s.soundOnline = _cbSoundOnline->isChecked();
	s.soundStartup = _cbSoundStartup->isChecked();

	s.defaultChatMode = (_cmbChatMode->currentIndex() == 1) ? ChatWindowMode::Separate : ChatWindowMode::Tabbed;
	s.compactMode = _cbCompactMode->isChecked();
	s.sendOnEnter = !_cbSendOnEnter->isChecked();
	s.showPopups = _cbShowPopups->isChecked();
	s.popupDurationSec = _spnPopupSec->value();
	s.flashUnread = _cbFlashUnread->isChecked();
	s.hideNativeHost = _cbHideNative->isChecked();
	s.showOfflineContacts = _cbShowOffline->isChecked();
	s.showGroups = _cbShowGroups->isChecked();
	s.showOnlineCounters = _cbShowCounters->isChecked();
	s.sortByRecent = _cbSortRecent->isChecked();
	s.skinPath = _edSkinPath->text().trimmed();
	s.contactFontSize = _spnFontSize->value();
	s.forceLightTitleBar = _cbForceLightTitle->isChecked();
	s.showReactions = _cbShowReactions->isChecked();

	s.autoCheckUpdates = _cbAutoCheckUpdates->isChecked();
	s.updateFeedUrl = _edUpdateFeedUrl->text().trimmed();
	return s;
}

} // namespace Gram2k
