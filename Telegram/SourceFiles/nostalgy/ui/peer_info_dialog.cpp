#include "nostalgy/ui/peer_info_dialog.h"

#include "nostalgy/model/shell_backend.h"
#include "nostalgy/ui/theme.h"
#include "nostalgy/ui/widgets.h"

#include <QtCore/QDir>
#include <QtCore/QStandardPaths>
#include <QtCore/QUrl>
#include <QtGui/QClipboard>
#include <QtGui/QDesktopServices>
#include <QtWidgets/QApplication>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QFrame>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QMenu>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QVBoxLayout>

namespace Nostalgy {
namespace {

constexpr int kRoleMsgId = Qt::UserRole + 1;
constexpr int kRolePeerId = Qt::UserRole + 2;
constexpr int kRoleTopicId = Qt::UserRole + 3;
constexpr int kRoleUrl = Qt::UserRole + 4;

QString dialogTitleFor(const ContactItem &c) {
	const QString handle = c.username.isEmpty() ? QString::number(c.peerId) : c.username;
	if (c.kind == ContactKind::Group) {
		return QStringLiteral("Информация о группе: %1").arg(c.displayName);
	}
	if (c.kind == ContactKind::Channel) {
		return QStringLiteral("Информация о канале: %1").arg(c.displayName);
	}
	return QStringLiteral("Информация о контакте: %1 [%2]").arg(c.displayName, handle);
}

void clearLayout(QLayout *lay) {
	if (!lay) return;
	while (auto *item = lay->takeAt(0)) {
		if (auto *w = item->widget()) {
			w->deleteLater();
		}
		if (auto *sub = item->layout()) {
			clearLayout(sub);
		}
		delete item;
	}
}

QLabel *makeReadOnlyField(const QString &value, QWidget *parent) {
	auto *lbl = new QLabel(value.isEmpty() ? QStringLiteral("—") : value, parent);
	lbl->setFont(Theme::uiFont(8, false));
	lbl->setWordWrap(true);
	lbl->setTextInteractionFlags(Qt::TextSelectableByMouse);
	lbl->setStyleSheet(QStringLiteral(
		"QLabel { background: #FFFFFF; border: 1px solid #B0B0B0; padding: 2px 6px; color: #000000; }"
	));
	return lbl;
}

} // namespace

PeerInfoDialog::PeerInfoDialog(PeerKey peerId, IShellBackend *backend, QWidget *parent)
: QDialog(parent)
, _peerId(peerId)
, _backend(backend) {
	if (_backend) {
		_contact = _backend->contact(_peerId);
	}
	setupUi();

	if (_backend) {
		connect(_backend, &IShellBackend::contactUpdated, this, [this](PeerKey id) {
			if (id == _peerId) {
				_contact = _backend->contact(_peerId);
				refreshOverview();
				refreshActionButtons();
			}
		});
		connect(_backend, &IShellBackend::topicsChanged, this, [this](PeerKey id) {
			if (id == _peerId) {
				refreshTopicsList();
			}
		});
		connect(_backend, &IShellBackend::sharedMediaLoaded, this,
			[this](PeerKey id, SharedMediaCategory cat, const QVector<MessageItem> &items) {
				if (id == _peerId) {
					populateSharedMedia(cat, items);
				}
			});
		connect(_backend, &IShellBackend::groupMembersLoaded, this,
			[this](PeerKey id, const QVector<PeerMemberItem> &members) {
				if (id == _peerId) {
					populateMembers(members);
				}
			});
		connect(_backend, &IShellBackend::peerGiftsLoaded, this,
			[this](PeerKey id, const QVector<GiftItem> &gifts) {
				if (id == _peerId) {
					populateGifts(gifts);
				}
			});

		_backend->requestFullPeerInfo(_peerId);
	}
}

void PeerInfoDialog::setupUi() {
	setWindowTitle(dialogTitleFor(_contact));
	setWindowIcon(Theme::icon(Theme::IconId::UserInfo));
	resize(560, 410);
	setMinimumSize(490, 350);
	setFont(Theme::uiFont(8, false));
	Theme::forceLightTitleBar(this);

	setStyleSheet(QStringLiteral(
		"QDialog { background: #F0F0F0; color: #000000; }"
		"QGroupBox { color: #000000; font-weight: bold; border: 1px solid #C0C0C0; margin-top: 8px; padding-top: 6px; }"
		"QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }"
		"QLabel { color: #000000; font-weight: normal; }"
		"QListWidget { background: #FFFFFF; color: #000000; border: 1px solid #A0A0A0; font-family: 'Tahoma'; font-size: 8pt; }"
		"QListWidget::item:selected { background: #C8E2FC; color: #000000; border: 1px solid #357EC9; }"
		"QTabWidget::pane { border: 1px solid #B0B0B0; background: #F4F4F4; }"
		"QTabBar::tab { background: #E6E6E6; color: #000000; border: 1px solid #B0B0B0; padding: 3px 10px; font-family: 'Tahoma'; font-size: 8pt; }"
		"QTabBar::tab:selected { background: #FFFFFF; border-bottom-color: #FFFFFF; font-weight: bold; }"
	));

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(8, 8, 8, 8);
	root->setSpacing(8);

	auto *body = new QHBoxLayout();
	body->setSpacing(10);

	// Left column: real peer avatar + adaptive section tabs
	auto *leftCol = new QVBoxLayout();
	leftCol->setSpacing(8);

	auto *avatarHolder = new QHBoxLayout();
	avatarHolder->addStretch(1);
	_avatarBox = new QLabel(this);
	_avatarBox->setFixedSize(64, 64);
	_avatarBox->setAlignment(Qt::AlignCenter);
	_avatarBox->setContentsMargins(0, 0, 0, 0);
	_avatarBox->setStyleSheet(QStringLiteral("QLabel { background: #FFFFFF; border: 1px solid #9A9A9A; padding: 0px; }"));
	avatarHolder->addWidget(_avatarBox);
	avatarHolder->addStretch(1);
	leftCol->addLayout(avatarHolder);

	_navList = new QListWidget(this);
	_navList->setFixedWidth(134);
	_navList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	_navList->setIconSize(QSize(16, 16));
	_navList->setStyleSheet(QStringLiteral(
		"QListWidget { background: #FFFFFF; color: #000000; border: 1px solid #A0A0A0; }"
		"QListWidget::item { height: 23px; padding-left: 4px; }"
		"QListWidget::item:selected { background: #C8E2FC; color: #000000; border: 1px solid #357EC9; }"
	));
	leftCol->addWidget(_navList, 1);

	body->addLayout(leftCol);

	// Right column: stacked modern Telegram pages
	_pages = new QStackedWidget(this);
	buildTabsForPeer();
	body->addWidget(_pages, 1);

	connect(_navList, &QListWidget::currentRowChanged, this, &PeerInfoDialog::onTabSelected);
	if (_navList->count() > 0) {
		_navList->setCurrentRow(0);
	}

	root->addLayout(body, 1);

	// Bottom bar: useful Telegram actions (no obsolete ICQ "Запрос данных" / "Сохранить")
	auto *buttons = new QHBoxLayout();
	buttons->setSpacing(6);

	if (!_contact.isForum) {
		_btnWrite = new QipActionButton(QStringLiteral("Написать"), this);
		_btnWrite->setFixedWidth(96);
		_btnWrite->setIcon(Theme::icon(Theme::IconId::SendBtn));
		connect(_btnWrite, &QPushButton::clicked, this, [this] {
			Q_EMIT openChatRequested(ChatKey{ _peerId, 0 });
			accept();
		});
		buttons->addWidget(_btnWrite);
	}

	_btnMute = new QipActionButton(QStringLiteral("Без звука"), this);
	_btnMute->setFixedWidth(104);
	connect(_btnMute, &QPushButton::clicked, this, [this] {
		if (_backend) {
			_backend->setChatMuted(_peerId, !_contact.isMuted);
		}
	});
	buttons->addWidget(_btnMute);

	if (!_contact.isSelf) {
		_btnArchive = new QipActionButton(QStringLiteral("В архив"), this);
		_btnArchive->setFixedWidth(104);
		_btnArchive->setIcon(Theme::icon(Theme::IconId::GroupsToggle));
		connect(_btnArchive, &QPushButton::clicked, this, [this] {
			if (_backend) {
				_backend->setChatArchived(_peerId, !_contact.isArchived);
			}
		});
		buttons->addWidget(_btnArchive);
	}

	buttons->addStretch(1);

	auto *btnClose = new QipActionButton(QStringLiteral("Закрыть"), this);
	btnClose->setFixedWidth(84);
	btnClose->setIcon(Theme::icon(Theme::IconId::CloseBtn));
	connect(btnClose, &QPushButton::clicked, this, &QDialog::accept);
	buttons->addWidget(btnClose);

	root->addLayout(buttons);

	refreshOverview();
	refreshActionButtons();
}

void PeerInfoDialog::buildTabsForPeer() {
	const auto addTab = [&](PageKind kind, Theme::IconId icon, const QString &title, QWidget *page) {
		_navList->addItem(new QListWidgetItem(Theme::icon(icon), title));
		_pages->addWidget(page);
		_tabs.append({ kind, title, page });
	};

	if (_contact.kind == ContactKind::Group) {
		addTab(PageKind::ProfileOverview, Theme::IconId::DetailsSummary, QStringLiteral("О группе"), buildOverviewPage());
		addTab(PageKind::Members, Theme::IconId::DetailsPersonal, QStringLiteral("Участники"), buildMembersPage());
		if (_contact.isForum) {
			addTab(PageKind::Topics, Theme::IconId::GroupsToggle, QStringLiteral("Ветки (Темы)"), buildTopicsPage());
		}
		addTab(PageKind::SharedPhotos, Theme::IconId::DetailsHome, QStringLiteral("Фото"), buildMediaGridPage(SharedMediaCategory::Photos));
		addTab(PageKind::SharedVideos, Theme::IconId::ModeToggle, QStringLiteral("Видео"), buildMediaGridPage(SharedMediaCategory::Videos));
		addTab(PageKind::SharedFiles, Theme::IconId::SaveChat, QStringLiteral("Файлы"), buildMediaListPage(SharedMediaCategory::Files));
		addTab(PageKind::SharedVoice, Theme::IconId::SoundToggle, QStringLiteral("Голосовые"), buildMediaListPage(SharedMediaCategory::VoiceAndAudio));
		addTab(PageKind::SharedLinks, Theme::IconId::Search, QStringLiteral("Ссылки"), buildLinksPage());
		addTab(PageKind::SharedGifs, Theme::IconId::Smiley, QStringLiteral("GIF"), buildMediaGridPage(SharedMediaCategory::Gifs));
	} else if (_contact.kind == ContactKind::Channel) {
		addTab(PageKind::ProfileOverview, Theme::IconId::DetailsSummary, QStringLiteral("О канале"), buildOverviewPage());
		addTab(PageKind::SharedPhotos, Theme::IconId::DetailsHome, QStringLiteral("Фото"), buildMediaGridPage(SharedMediaCategory::Photos));
		addTab(PageKind::SharedVideos, Theme::IconId::ModeToggle, QStringLiteral("Видео"), buildMediaGridPage(SharedMediaCategory::Videos));
		addTab(PageKind::SharedFiles, Theme::IconId::SaveChat, QStringLiteral("Файлы"), buildMediaListPage(SharedMediaCategory::Files));
		addTab(PageKind::SharedLinks, Theme::IconId::Search, QStringLiteral("Ссылки"), buildLinksPage());
		addTab(PageKind::SharedGifs, Theme::IconId::Smiley, QStringLiteral("GIF"), buildMediaGridPage(SharedMediaCategory::Gifs));
		addTab(PageKind::Gifts, Theme::IconId::DetailsUnique, QStringLiteral("Подарки"), buildGiftsPage());
	} else {
		// User or Bot
		addTab(PageKind::ProfileOverview, Theme::IconId::DetailsSummary, QStringLiteral("Профиль"), buildOverviewPage());
		addTab(PageKind::SharedPhotos, Theme::IconId::DetailsHome, QStringLiteral("Фото"), buildMediaGridPage(SharedMediaCategory::Photos));
		addTab(PageKind::SharedVideos, Theme::IconId::ModeToggle, QStringLiteral("Видео"), buildMediaGridPage(SharedMediaCategory::Videos));
		addTab(PageKind::SharedFiles, Theme::IconId::SaveChat, QStringLiteral("Файлы"), buildMediaListPage(SharedMediaCategory::Files));
		addTab(PageKind::SharedVoice, Theme::IconId::SoundToggle, QStringLiteral("Голосовые"), buildMediaListPage(SharedMediaCategory::VoiceAndAudio));
		addTab(PageKind::SharedLinks, Theme::IconId::Search, QStringLiteral("Ссылки"), buildLinksPage());
		addTab(PageKind::SharedGifs, Theme::IconId::Smiley, QStringLiteral("GIF"), buildMediaGridPage(SharedMediaCategory::Gifs));
		addTab(PageKind::Gifts, Theme::IconId::DetailsUnique, QStringLiteral("Подарки"), buildGiftsPage());
	}
}

QWidget *PeerInfoDialog::buildOverviewPage() {
	auto *scroll = new QScrollArea(this);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; }"));

	auto *holder = new QWidget(scroll);
	_overviewLay = new QVBoxLayout(holder);
	_overviewLay->setContentsMargins(0, 0, 2, 0);
	_overviewLay->setSpacing(6);
	scroll->setWidget(holder);
	return scroll;
}

QWidget *PeerInfoDialog::buildMediaGridPage(SharedMediaCategory category) {
	QString title = QStringLiteral("Общие видео и кружки");
	if (category == SharedMediaCategory::Photos) {
		title = QStringLiteral("Общие фотографии");
	} else if (category == SharedMediaCategory::Gifs) {
		title = QStringLiteral("GIF / Анимации");
	}
	auto *box = new QGroupBox(title, this);
	auto *lay = new QVBoxLayout(box);
	lay->setContentsMargins(6, 10, 6, 6);

	auto *grid = new QListWidget(box);
	grid->setViewMode(QListView::IconMode);
	grid->setResizeMode(QListView::Adjust);
	grid->setMovement(QListView::Static);
	grid->setWrapping(true);
	grid->setIconSize(QSize(96, 72));
	grid->setGridSize(QSize(112, 98));
	grid->setSpacing(4);
	grid->setWordWrap(true);
	grid->setContextMenuPolicy(Qt::CustomContextMenu);
	grid->addItem(new QListWidgetItem(QStringLiteral("Загрузка...")));
	connect(grid, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
		if (!item || !_backend) return;
		const MessageKey mid = item->data(kRoleMsgId).toLongLong();
		const MessageKey tid = item->data(kRoleTopicId).toLongLong();
		if (mid != 0) {
			_backend->openMedia(ChatKey{ _peerId, tid }, mid);
		}
	});
	connect(grid, &QWidget::customContextMenuRequested, this, [this, grid, category](const QPoint &pos) {
		showMediaContextMenu(grid, category, pos);
	});

	lay->addWidget(grid, 1);
	_mediaLists.insert(static_cast<int>(category), grid);
	return box;
}

QWidget *PeerInfoDialog::buildMediaListPage(SharedMediaCategory category) {
	const QString title = (category == SharedMediaCategory::Files)
		? QStringLiteral("Общие файлы")
		: QStringLiteral("Голосовые сообщения и аудио");
	auto *box = new QGroupBox(title, this);
	auto *lay = new QVBoxLayout(box);
	lay->setContentsMargins(6, 10, 6, 6);

	auto *list = new QListWidget(box);
	list->setIconSize(QSize(16, 16));
	list->setContextMenuPolicy(Qt::CustomContextMenu);
	list->addItem(new QListWidgetItem(QStringLiteral("Загрузка...")));
	connect(list, &QListWidget::itemClicked, this, [this, category](QListWidgetItem *item) {
		if (!item || !_backend) return;
		const MessageKey mid = item->data(kRoleMsgId).toLongLong();
		const MessageKey tid = item->data(kRoleTopicId).toLongLong();
		if (mid == 0) return;
		if (category == SharedMediaCategory::VoiceAndAudio) {
			_backend->toggleVoicePlayback(ChatKey{ _peerId, tid }, mid);
		} else {
			_backend->openMedia(ChatKey{ _peerId, tid }, mid);
		}
	});
	connect(list, &QWidget::customContextMenuRequested, this, [this, list, category](const QPoint &pos) {
		showMediaContextMenu(list, category, pos);
	});

	lay->addWidget(list, 1);
	_mediaLists.insert(static_cast<int>(category), list);
	return box;
}

QWidget *PeerInfoDialog::buildLinksPage() {
	auto *box = new QGroupBox(QStringLiteral("Общие ссылки"), this);
	auto *lay = new QVBoxLayout(box);
	lay->setContentsMargins(6, 10, 6, 6);

	_linksList = new QListWidget(box);
	_linksList->setIconSize(QSize(16, 16));
	_linksList->setContextMenuPolicy(Qt::CustomContextMenu);
	_linksList->addItem(new QListWidgetItem(QStringLiteral("Загрузка ссылок...")));
	connect(_linksList, &QListWidget::itemClicked, this, [](QListWidgetItem *item) {
		if (!item) return;
		const QString urlStr = item->data(kRoleUrl).toString();
		if (!urlStr.isEmpty()) {
			QDesktopServices::openUrl(QUrl::fromUserInput(urlStr));
		}
	});
	connect(_linksList, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		showMediaContextMenu(_linksList, SharedMediaCategory::Links, pos);
	});
	lay->addWidget(_linksList, 1);

	_mediaLists.insert(static_cast<int>(SharedMediaCategory::Links), _linksList);
	return box;
}

QWidget *PeerInfoDialog::buildMembersPage() {
	auto *box = new QGroupBox(QStringLiteral("Участники группы"), this);
	auto *lay = new QVBoxLayout(box);
	lay->setContentsMargins(6, 10, 6, 6);
	lay->setSpacing(4);

	_membersStatus = new QLabel(QStringLiteral("Загрузка участников..."), box);
	_membersStatus->setStyleSheet(QStringLiteral("QLabel { color: #506478; }"));
	lay->addWidget(_membersStatus);

	_membersList = new QListWidget(box);
	_membersList->setIconSize(QSize(16, 16));
	_membersList->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(_membersList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
		if (!item) return;
		const PeerKey memberPeer = item->data(kRolePeerId).toULongLong();
		if (memberPeer != 0) {
			Q_EMIT openChatRequested(ChatKey{ memberPeer, 0 });
			accept();
		}
	});
	connect(_membersList, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		auto *item = _membersList->itemAt(pos);
		if (!item) return;
		const PeerKey memberPeer = item->data(kRolePeerId).toULongLong();
		if (memberPeer == 0) return;
		QMenu menu(this);
		menu.setStyleSheet(Theme::popupMenuStyleSheet());
		QAction *actWrite = menu.addAction(Theme::icon(Theme::IconId::SendBtn), QStringLiteral("Написать"));
		QAction *actInfo = menu.addAction(Theme::icon(Theme::IconId::UserInfo), QStringLiteral("Информация о контакте"));
		QAction *chosen = menu.exec(_membersList->viewport()->mapToGlobal(pos));
		if (chosen == actWrite) {
			Q_EMIT openChatRequested(ChatKey{ memberPeer, 0 });
			accept();
		} else if (chosen == actInfo) {
			Q_EMIT openPeerInfoRequested(memberPeer);
		}
	});
	lay->addWidget(_membersList, 1);
	return box;
}

QWidget *PeerInfoDialog::buildTopicsPage() {
	auto *box = new QGroupBox(QStringLiteral("Текстовые ветки форума"), this);
	auto *lay = new QVBoxLayout(box);
	lay->setContentsMargins(6, 10, 6, 6);

	_topicsList = new QListWidget(box);
	_topicsList->setIconSize(QSize(16, 16));
	connect(_topicsList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
		if (!item) return;
		const MessageKey tid = item->data(kRoleTopicId).toLongLong();
		if (tid != 0) {
			Q_EMIT openChatRequested(ChatKey{ _peerId, tid });
			accept();
		}
	});
	lay->addWidget(_topicsList, 1);
	refreshTopicsList();
	return box;
}

QWidget *PeerInfoDialog::buildGiftsPage() {
	auto *box = new QGroupBox(QStringLiteral("Подарки профиля"), this);
	auto *lay = new QVBoxLayout(box);
	lay->setContentsMargins(6, 10, 6, 6);
	lay->setSpacing(4);

	_giftsStatus = new QLabel(QStringLiteral("Загрузка подарков..."), box);
	_giftsStatus->setStyleSheet(QStringLiteral("QLabel { color: #506478; }"));
	lay->addWidget(_giftsStatus);

	_giftsList = new QListWidget(box);
	_giftsList->setIconSize(QSize(44, 44));
	_giftsList->setSpacing(3);
	_giftsList->setWordWrap(true);
	lay->addWidget(_giftsList, 1);
	return box;
}

void PeerInfoDialog::refreshOverview() {
	setWindowTitle(dialogTitleFor(_contact));
	if (!_contact.avatar.isNull()) {
		_avatarBox->setPixmap(QPixmap::fromImage(
			_contact.avatar.scaled(62, 62, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)));
	} else {
		_avatarBox->setPixmap(Theme::iconPixmap(Theme::IconId::AppLogoLarge, 52));
	}

	if (!_overviewLay) return;
	clearLayout(_overviewLay);

	const QString boxTitle = (_contact.kind == ContactKind::Group)
		? QStringLiteral("Информация о группе")
		: (_contact.kind == ContactKind::Channel
			? QStringLiteral("Информация о канале")
			: QStringLiteral("Профиль Telegram"));
	auto *box = new QGroupBox(boxTitle);
	auto *form = new QFormLayout(box);
	form->setContentsMargins(10, 12, 10, 10);
	form->setSpacing(6);

	form->addRow(new QLabel(QStringLiteral("Название / Имя:"), box), makeReadOnlyField(_contact.displayName, box));
	if (!_contact.username.isEmpty()) {
		form->addRow(new QLabel(QStringLiteral("Username:"), box), makeReadOnlyField(_contact.username, box));
	}
	if (_contact.kind == ContactKind::User || _contact.kind == ContactKind::Bot) {
		if (!_contact.phone.isEmpty()) {
			form->addRow(new QLabel(QStringLiteral("Телефон:"), box), makeReadOnlyField(_contact.phone, box));
		}
		form->addRow(new QLabel(QStringLiteral("Статус:"), box), makeReadOnlyField(
			_contact.statusText.isEmpty() ? Theme::statusLabelRu(_contact.status) : _contact.statusText, box));
		if (!_contact.birthdayText.isEmpty()) {
			form->addRow(new QLabel(QStringLiteral("День рождения:"), box), makeReadOnlyField(_contact.birthdayText, box));
		}
		if (_contact.commonChatsCount > 0) {
			form->addRow(new QLabel(QStringLiteral("Общих групп:"), box), makeReadOnlyField(QString::number(_contact.commonChatsCount), box));
		}
	} else {
		if (_contact.membersCount > 0) {
			const QString countStr = (_contact.onlineCount > 0)
				? QStringLiteral("%1 (в сети: %2)").arg(_contact.membersCount).arg(_contact.onlineCount)
				: QString::number(_contact.membersCount);
			form->addRow(
				new QLabel(_contact.kind == ContactKind::Channel ? QStringLiteral("Подписчиков:") : QStringLiteral("Участников:"), box),
				makeReadOnlyField(countStr, box));
		}
		if (_contact.isForum) {
			form->addRow(new QLabel(QStringLiteral("Тип сообщества:"), box), makeReadOnlyField(QStringLiteral("Форум с текстовыми ветками (Topics)"), box));
		}
	}

	if (!_contact.about.isEmpty()) {
		form->addRow(
			new QLabel(_contact.kind == ContactKind::User ? QStringLiteral("О себе:") : QStringLiteral("Описание:"), box),
			makeReadOnlyField(_contact.about, box));
	}
	form->addRow(new QLabel(QStringLiteral("Telegram Peer ID:"), box), makeReadOnlyField(QString::number(_contact.peerId), box));

	_overviewLay->addWidget(box);
	_overviewLay->addStretch(1);
}

void PeerInfoDialog::refreshActionButtons() {
	if (_btnMute) {
		_btnMute->setText(_contact.isMuted ? QStringLiteral("Вкл. звук") : QStringLiteral("Без звука"));
		_btnMute->setIcon(Theme::icon(_contact.isMuted ? Theme::IconId::SoundToggle : Theme::IconId::SoundMuted));
	}
	if (_btnArchive) {
		_btnArchive->setText(_contact.isArchived ? QStringLiteral("Из архива") : QStringLiteral("В архив"));
	}
}

void PeerInfoDialog::refreshTopicsList() {
	if (!_topicsList || !_backend) return;
	_topicsList->clear();
	const auto topics = _backend->topics(_peerId);
	if (topics.isEmpty()) {
		_topicsList->addItem(new QListWidgetItem(QStringLiteral("Загрузка веток форума...")));
		return;
	}
	for (const auto &t : topics) {
		QString label = QStringLiteral("# %1").arg(t.title);
		if (t.unreadCount > 0) {
			label += QStringLiteral(" (%1)").arg(t.unreadCount);
		}
		if (t.isClosed) {
			label += QStringLiteral(" [закрыта]");
		}
		auto *item = new QListWidgetItem(Theme::icon(Theme::IconId::GroupsToggle), label);
		item->setData(kRoleTopicId, QVariant::fromValue<qlonglong>(t.topicRootId));
		_topicsList->addItem(item);
	}
}

void PeerInfoDialog::onTabSelected(int row) {
	if (row < 0 || row >= _tabs.size()) return;
	_pages->setCurrentIndex(row);
	if (!_backend || _requestedPages.contains(row)) return;
	_requestedPages.insert(row);

	switch (_tabs[row].kind) {
	case PageKind::ProfileOverview:
		_backend->requestFullPeerInfo(_peerId);
		break;
	case PageKind::Members:
		_backend->requestGroupMembers(_peerId);
		break;
	case PageKind::Topics:
		_backend->requestTopics(_peerId);
		break;
	case PageKind::SharedPhotos:
		_backend->requestSharedMedia(_peerId, SharedMediaCategory::Photos);
		break;
	case PageKind::SharedVideos:
		_backend->requestSharedMedia(_peerId, SharedMediaCategory::Videos);
		break;
	case PageKind::SharedFiles:
		_backend->requestSharedMedia(_peerId, SharedMediaCategory::Files);
		break;
	case PageKind::SharedVoice:
		_backend->requestSharedMedia(_peerId, SharedMediaCategory::VoiceAndAudio);
		break;
	case PageKind::SharedLinks:
		_backend->requestSharedMedia(_peerId, SharedMediaCategory::Links);
		break;
	case PageKind::SharedGifs:
		_backend->requestSharedMedia(_peerId, SharedMediaCategory::Gifs);
		break;
	case PageKind::Gifts:
		_backend->requestPeerGifts(_peerId);
		break;
	}
}

void PeerInfoDialog::populateSharedMedia(SharedMediaCategory category, const QVector<MessageItem> &items) {
	auto *list = _mediaLists.value(static_cast<int>(category), nullptr);
	if (!list) return;
	list->clear();
	if (items.isEmpty()) {
		list->addItem(new QListWidgetItem(QStringLiteral("Пусто — элементов этой категории пока нет.")));
		return;
	}

	const bool isGrid = (category == SharedMediaCategory::Photos
		|| category == SharedMediaCategory::Videos
		|| category == SharedMediaCategory::Gifs);

	for (const auto &m : items) {
		QListWidgetItem *it = nullptr;
		if (isGrid) {
			const QString caption = m.attachmentMeta.isEmpty()
				? m.timestamp.toString(QStringLiteral("dd.MM.yy"))
				: m.attachmentMeta;
			QIcon ico;
			if (!m.thumbnail.isNull()) {
				ico = QIcon(QPixmap::fromImage(m.thumbnail.scaled(96, 72, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
			} else {
				ico = Theme::icon(category == SharedMediaCategory::Videos ? Theme::IconId::ModeToggle : Theme::IconId::DetailsHome);
			}
			it = new QListWidgetItem(ico, caption);
			it->setToolTip(QStringLiteral("%1 • %2").arg(m.attachmentTitle, m.timestamp.toString(QStringLiteral("dd.MM.yyyy HH:mm"))));
		} else if (category == SharedMediaCategory::Links) {
			QString preview = m.text.simplified();
			if (preview.size() > 96) preview = preview.left(96) + QStringLiteral("...");
			it = new QListWidgetItem(
				Theme::icon(Theme::IconId::Search),
				QStringLiteral("%1 — %2").arg(m.timestamp.toString(QStringLiteral("dd.MM.yy")), preview));
			// Extract first http(s) URL if present
			const int pos = m.text.indexOf(QStringLiteral("http"));
			if (pos >= 0) {
				int end = pos;
				while (end < m.text.size() && !m.text[end].isSpace()) ++end;
				it->setData(kRoleUrl, m.text.mid(pos, end - pos));
			}
		} else {
			const QString meta = m.attachmentMeta.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(m.attachmentMeta);
			const QString label = QStringLiteral("%1%2 — %3 • %4")
				.arg(m.attachmentTitle, meta, m.senderName, m.timestamp.toString(QStringLiteral("dd.MM.yyyy HH:mm")));
			const auto ico = (category == SharedMediaCategory::VoiceAndAudio)
				? Theme::icon(Theme::IconId::SoundToggle)
				: Theme::icon(Theme::IconId::SaveChat);
			it = new QListWidgetItem(ico, label);
		}
		it->setData(kRoleMsgId, QVariant::fromValue<qlonglong>(m.id));
		it->setData(kRoleTopicId, QVariant::fromValue<qlonglong>(m.topicRootId));
		list->addItem(it);
	}
}

void PeerInfoDialog::showMediaContextMenu(QListWidget *list, SharedMediaCategory category, const QPoint &pos) {
	if (!list || !_backend) return;
	auto *item = list->itemAt(pos);
	if (!item) return;
	const MessageKey msgId = item->data(kRoleMsgId).toLongLong();
	if (msgId == 0) return;
	const MessageKey topicId = item->data(kRoleTopicId).toLongLong();
	const ChatKey targetChat{ _peerId, topicId };
	const QString urlStr = item->data(kRoleUrl).toString();

	QMenu menu(this);
	menu.setStyleSheet(Theme::popupMenuStyleSheet());

	QAction *actOpen = nullptr;
	if (category == SharedMediaCategory::Links) {
		actOpen = menu.addAction(Theme::icon(Theme::IconId::Search), QStringLiteral("Открыть в браузере"));
		actOpen->setEnabled(!urlStr.isEmpty());
	} else if (category == SharedMediaCategory::VoiceAndAudio) {
		actOpen = menu.addAction(Theme::icon(Theme::IconId::SoundToggle), QStringLiteral("Воспроизвести"));
	} else {
		actOpen = menu.addAction(Theme::icon(Theme::IconId::UserInfo), QStringLiteral("Открыть"));
	}

	QAction *actGoTo = menu.addAction(Theme::icon(Theme::IconId::History), QStringLiteral("Перейти к сообщению"));
	menu.addSeparator();

	QAction *actCopyUrl = nullptr;
	QAction *actSaveAs = nullptr;
	QAction *actShowFolder = nullptr;
	if (category == SharedMediaCategory::Links) {
		actCopyUrl = menu.addAction(Theme::icon(Theme::IconId::Quote), QStringLiteral("Копировать ссылку"));
		actCopyUrl->setEnabled(!urlStr.isEmpty());
	} else {
		actSaveAs = menu.addAction(Theme::icon(Theme::IconId::SaveChat), QStringLiteral("Сохранить как..."));
		const QString localPath = _backend->mediaLocalFilePath(targetChat, msgId);
		actShowFolder = menu.addAction(Theme::icon(Theme::IconId::GroupsToggle), QStringLiteral("Показать на диске"));
		actShowFolder->setEnabled(!localPath.isEmpty());
	}

	QAction *chosen = menu.exec(list->viewport()->mapToGlobal(pos));
	if (!chosen) return;

	if (chosen == actOpen) {
		if (category == SharedMediaCategory::Links) {
			if (!urlStr.isEmpty()) {
				QDesktopServices::openUrl(QUrl::fromUserInput(urlStr));
			}
		} else if (category == SharedMediaCategory::VoiceAndAudio) {
			_backend->toggleVoicePlayback(targetChat, msgId);
		} else {
			_backend->openMedia(targetChat, msgId);
		}
	} else if (chosen == actGoTo) {
		Q_EMIT goToMessageRequested(targetChat, msgId);
		accept();
	} else if (chosen == actCopyUrl) {
		if (!urlStr.isEmpty()) {
			if (auto *cb = QApplication::clipboard()) {
				cb->setText(urlStr);
			}
		}
	} else if (chosen == actSaveAs) {
		const QString suggested = _backend->suggestedMediaFileName(targetChat, msgId);
		const QString baseDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
		const QString dest = QFileDialog::getSaveFileName(
			this,
			QStringLiteral("Сохранить как"),
			QDir(baseDir).filePath(suggested));
		if (!dest.isEmpty()) {
			_backend->saveMediaToFile(targetChat, msgId, dest);
		}
	} else if (chosen == actShowFolder) {
		_backend->showMediaInFolder(targetChat, msgId);
	}
}

void PeerInfoDialog::populateMembers(const QVector<PeerMemberItem> &members) {
	if (!_membersList) return;
	_membersList->clear();
	if (members.isEmpty()) {
		if (_membersStatus) _membersStatus->setText(QStringLiteral("Список участников скрыт или пуст."));
		return;
	}
	if (_membersStatus) {
		_membersStatus->setText(QStringLiteral("Показано участников: %1").arg(members.size()));
	}
	for (const auto &m : members) {
		QString label = m.displayName;
		if (!m.username.isEmpty()) {
			label += QStringLiteral(" (%1)").arg(m.username);
		}
		if (!m.roleLabel.isEmpty()) {
			label += QStringLiteral(" [%1]").arg(m.roleLabel);
		}
		auto *it = new QListWidgetItem(Theme::icon(Theme::statusIconId(m.status)), label);
		it->setData(kRolePeerId, QVariant::fromValue<qulonglong>(m.peerId));
		_membersList->addItem(it);
	}
}

void PeerInfoDialog::populateGifts(const QVector<GiftItem> &gifts) {
	if (!_giftsList) return;
	_giftsList->clear();
	if (gifts.isEmpty()) {
		if (_giftsStatus) _giftsStatus->setText(QStringLiteral("У этого профиля нет отображаемых подарков."));
		return;
	}
	if (_giftsStatus) {
		_giftsStatus->setText(QStringLiteral("Подарков в профиле: %1").arg(gifts.size()));
	}
	for (const auto &g : gifts) {
		QString title = g.title.isEmpty() ? QStringLiteral("Подарок Telegram") : g.title;
		if (g.isUnique && g.uniqueNumber > 0) {
			title += QStringLiteral(" #%1").arg(g.uniqueNumber);
		}
		QString details;
		if (g.stars > 0) {
			details += QStringLiteral("★ %1").arg(g.stars);
		}
		if (!g.senderName.isEmpty()) {
			if (!details.isEmpty()) details += QStringLiteral(" • ");
			details += QStringLiteral("от %1").arg(g.senderName);
		}
		if (g.date.isValid()) {
			if (!details.isEmpty()) details += QStringLiteral(" • ");
			details += g.date.toString(QStringLiteral("dd.MM.yyyy"));
		}
		QString text = title;
		if (!details.isEmpty()) text += QStringLiteral("\n") + details;
		if (!g.messageText.isEmpty()) text += QStringLiteral("\n«%1»").arg(g.messageText);

		QIcon ico = !g.thumbnail.isNull()
			? QIcon(QPixmap::fromImage(g.thumbnail.scaled(44, 44, Qt::KeepAspectRatio, Qt::SmoothTransformation)))
			: Theme::icon(Theme::IconId::DetailsUnique);
		_giftsList->addItem(new QListWidgetItem(ico, text));
	}
}

void PeerInfoDialog::selectTabByTitle(const QString &title) {
	for (int i = 0; i < _tabs.size(); ++i) {
		if (_tabs[i].title == title) {
			_navList->setCurrentRow(i);
			return;
		}
	}
}

void PeerInfoDialog::selectTabIndex(int index) {
	if (index >= 0 && index < _navList->count()) {
		_navList->setCurrentRow(index);
	}
}

} // namespace Nostalgy
