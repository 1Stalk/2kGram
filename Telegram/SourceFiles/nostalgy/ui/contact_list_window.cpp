#include "nostalgy/ui/contact_list_window.h"

#include "nostalgy/model/shell_backend.h"
#include "nostalgy/ui/theme.h"
#include "nostalgy/ui/widgets.h"

#include <QtCore/QMap>
#include <QtCore/QTimer>
#include <QtGui/QContextMenuEvent>
#include <QtGui/QKeyEvent>
#include <QtGui/QLinearGradient>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMenu>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QVBoxLayout>

namespace Nostalgy {
namespace {

constexpr int kGroupRowHeight = 18;
constexpr int kContactRowHeight = 20;
constexpr int kTopicRowHeight = 19;

const QString kArchivedGroupName = QStringLiteral("Архив");

QString resolvedGroup(const ContactItem &c) {
	if (c.isArchived) {
		return kArchivedGroupName;
	}
	if (!c.groupName.isEmpty()) {
		return c.groupName;
	}
	if (c.kind == ContactKind::Group) {
		return QStringLiteral("Groups");
	}
	if (c.kind == ContactKind::Channel) {
		return QStringLiteral("Channels");
	}
	if (c.kind == ContactKind::Bot) {
		return QStringLiteral("Bots");
	}
	return QStringLiteral("Friends");
}

bool isContactOnline(const ContactItem &c) {
	return c.status != OnlineStatus::Offline;
}

QString peerInfoActionLabel(const ContactItem &c) {
	if (c.kind == ContactKind::Group) {
		return QStringLiteral("Информация о группе");
	}
	if (c.kind == ContactKind::Channel) {
		return QStringLiteral("Информация о канале");
	}
	return QStringLiteral("Информация о контакте");
}

} // namespace

ContactListView::ContactListView(QWidget *parent)
: QAbstractScrollArea(parent) {
	setFrameShape(QFrame::StyledPanel);
	setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	setFocusPolicy(Qt::StrongFocus);
	setStyleSheet(QStringLiteral(
		"QAbstractScrollArea { border: 1px solid #A0A0A0; background: #F7FBFF; }"
	));
	// Archive group is collapsed by default so it stays tidy at the bottom of the list.
	_collapsedGroups.insert(kArchivedGroupName);
}

void ContactListView::setContacts(
		const QVector<ContactItem> &contacts,
		const QHash<PeerKey, QVector<TopicItem>> &topicsByPeer,
		bool showOffline,
		bool showGroups,
		const QString &filter) {
	_allContacts = contacts;
	_topicsByPeer = topicsByPeer;
	_showOffline = showOffline;
	_showGroups = showGroups;
	_filter = filter.trimmed();
	rebuildRows();
}

void ContactListView::selectPeer(PeerKey peerId) {
	for (int i = 0; i < _rows.size(); ++i) {
		if (_rows[i].kind == RowKind::Contact && _rows[i].contact.peerId == peerId) {
			_selectedRow = i;
			viewport()->update();
			return;
		}
	}
}

void ContactListView::expandAndScrollToGroup(const QString &groupName) {
	_collapsedGroups.remove(groupName);
	rebuildRows();
	int y = 0;
	for (int i = 0; i < _rows.size(); ++i) {
		if (_rows[i].kind == RowKind::GroupHeader && _rows[i].groupName == groupName) {
			_selectedRow = i;
			if (auto *sb = verticalScrollBar()) {
				sb->setValue(qMin(y, sb->maximum()));
			}
			viewport()->update();
			return;
		}
		y += rowHeight(_rows[i]);
	}
}

void ContactListView::setForumExpanded(PeerKey peerId, bool expanded) {
	if (expanded) {
		_expandedForums.insert(peerId);
		Q_EMIT forumTopicsRequested(peerId);
	} else {
		_expandedForums.remove(peerId);
	}
	rebuildRows();
}

void ContactListView::toggleForumNode(PeerKey peerId) {
	if (_expandedForums.contains(peerId)) {
		_expandedForums.remove(peerId);
	} else {
		_expandedForums.insert(peerId);
		Q_EMIT forumTopicsRequested(peerId);
	}
	rebuildRows();
}

void ContactListView::toggleFlashPhase() {
	_flashOn = !_flashOn;
	for (const auto &r : _rows) {
		if (r.kind == RowKind::Contact && (r.contact.hasIncomingFlash || r.contact.unreadCount > 0)) {
			viewport()->update();
			break;
		}
		if (r.kind == RowKind::Topic && r.topic.unreadCount > 0) {
			viewport()->update();
			break;
		}
	}
}

void ContactListView::rebuildRows() {
	ChatKey prevSelectedChat;
	QString prevGroup;
	if (_selectedRow >= 0 && _selectedRow < _rows.size()) {
		const auto &r = _rows[_selectedRow];
		if (r.kind == RowKind::GroupHeader) {
			prevGroup = r.groupName;
		} else if (r.kind == RowKind::Topic) {
			prevSelectedChat = { r.topic.peerId, r.topic.topicRootId };
		} else {
			prevSelectedChat = { r.contact.peerId, 0 };
		}
	}

	_rows.clear();

	const auto appendContactAndTopics = [&](const ContactItem &c) {
		Row cr;
		cr.kind = RowKind::Contact;
		cr.contact = c;
		cr.expanded = c.isForum && _expandedForums.contains(c.peerId);
		_rows.append(cr);

		if (c.isForum && (_expandedForums.contains(c.peerId) || !_filter.isEmpty())) {
			const auto topics = _topicsByPeer.value(c.peerId);
			for (const auto &t : topics) {
				if (!_filter.isEmpty()
					&& !t.title.contains(_filter, Qt::CaseInsensitive)
					&& !c.displayName.contains(_filter, Qt::CaseInsensitive)) {
					continue;
				}
				Row tr;
				tr.kind = RowKind::Topic;
				tr.contact = c;
				tr.topic = t;
				_rows.append(tr);
			}
		}
	};

	const auto matchesFilter = [&](const ContactItem &c) {
		if (_filter.isEmpty()) return true;
		if (c.displayName.contains(_filter, Qt::CaseInsensitive)
			|| c.username.contains(_filter, Qt::CaseInsensitive)
			|| c.groupName.contains(_filter, Qt::CaseInsensitive)) {
			return true;
		}
		if (c.isForum) {
			for (const auto &t : _topicsByPeer.value(c.peerId)) {
				if (t.title.contains(_filter, Qt::CaseInsensitive)) {
					return true;
				}
			}
		}
		return false;
	};

	if (!_showGroups) {
		for (const auto &c : _allContacts) {
			if (c.isArchived && _filter.isEmpty()) continue;
			if (!_showOffline && !isContactOnline(c) && !c.hasIncomingFlash && c.unreadCount == 0) {
				continue;
			}
			if (!matchesFilter(c)) continue;
			appendContactAndTopics(c);
		}
	} else {
		QVector<QString> groupOrder;
		QMap<QString, QVector<ContactItem>> grouped;
		bool hasArchived = false;
		for (const auto &c : _allContacts) {
			const QString g = resolvedGroup(c);
			if (g == kArchivedGroupName) {
				hasArchived = true;
			} else if (!grouped.contains(g)) {
				groupOrder.append(g);
			}
			grouped[g].append(c);
		}
		// Always place Archived group at the very bottom when present.
		if (hasArchived) {
			groupOrder.append(kArchivedGroupName);
		}

		for (const QString &g : groupOrder) {
			const auto &members = grouped[g];
			int onlineCnt = 0;
			int totalCnt = members.size();
			QVector<ContactItem> visible;
			for (const auto &c : members) {
				if (isContactOnline(c)) ++onlineCnt;
				if (!_showOffline && !isContactOnline(c) && !c.hasIncomingFlash && c.unreadCount == 0 && !c.isArchived) {
					continue;
				}
				if (!matchesFilter(c)) continue;
				visible.append(c);
			}
			if (!_filter.isEmpty() && visible.isEmpty()) {
				continue;
			}

			const bool expanded = !_filter.isEmpty() || !_collapsedGroups.contains(g);
			Row hdr;
			hdr.kind = RowKind::GroupHeader;
			hdr.groupName = g;
			hdr.onlineCount = onlineCnt;
			hdr.totalCount = totalCnt;
			hdr.expanded = expanded;
			_rows.append(hdr);

			if (expanded) {
				for (const auto &c : visible) {
					appendContactAndTopics(c);
				}
			}
		}
	}

	_selectedRow = -1;
	for (int i = 0; i < _rows.size(); ++i) {
		const auto &r = _rows[i];
		if (!prevGroup.isEmpty() && r.kind == RowKind::GroupHeader && r.groupName == prevGroup) {
			_selectedRow = i;
			break;
		}
		if (prevSelectedChat.isValid()) {
			if (r.kind == RowKind::Topic && r.topic.peerId == prevSelectedChat.peerId && r.topic.topicRootId == prevSelectedChat.topicRootId) {
				_selectedRow = i;
				break;
			}
			if (r.kind == RowKind::Contact && !prevSelectedChat.isTopic() && r.contact.peerId == prevSelectedChat.peerId) {
				_selectedRow = i;
				break;
			}
		}
	}

	updateScrollBar();
	viewport()->update();
}

int ContactListView::rowHeight(const Row &r) const {
	if (r.kind == RowKind::GroupHeader) return kGroupRowHeight;
	if (r.kind == RowKind::Topic) return kTopicRowHeight;
	return kContactRowHeight;
}

void ContactListView::updateScrollBar() {
	int totalH = 2;
	for (const auto &r : _rows) {
		totalH += rowHeight(r);
	}
	const int viewH = viewport()->height();
	verticalScrollBar()->setPageStep(viewH);
	verticalScrollBar()->setRange(0, qMax(0, totalH - viewH));
}

int ContactListView::rowAtY(int y) const {
	const int scrollY = verticalScrollBar()->value();
	int curY = 2 - scrollY;
	for (int i = 0; i < _rows.size(); ++i) {
		const int h = rowHeight(_rows[i]);
		if (y >= curY && y < curY + h) {
			return i;
		}
		curY += h;
	}
	return -1;
}

void ContactListView::paintEvent(QPaintEvent *) {
	QPainter p(viewport());
	p.setRenderHint(QPainter::Antialiasing, false);
	const QRect vr = viewport()->rect();

	QLinearGradient bg(0, 0, vr.width(), 0);
	bg.setColorAt(0.0, Theme::Colors::ListGradLeft);
	bg.setColorAt(1.0, Theme::Colors::ListGradRight);
	p.fillRect(vr, bg);

	const QFont groupFont = Theme::uiFont(8, true);
	const QFont regularFont = Theme::uiFont(8, false);
	const QFont boldFont = Theme::uiFont(8, true);

	int y = 2 - verticalScrollBar()->value();
	for (int i = 0; i < _rows.size(); ++i) {
		const auto &r = _rows[i];
		const int h = rowHeight(r);
		if (y + h >= 0 && y <= vr.height()) {
			const QRect rowRect(2, y, vr.width() - 4, h);
			const bool selected = (i == _selectedRow);

			if (selected) {
				QLinearGradient sel(0, rowRect.top(), 0, rowRect.bottom());
				sel.setColorAt(0.0, Theme::Colors::FocusTop);
				sel.setColorAt(1.0, Theme::Colors::FocusBottom);
				p.fillRect(rowRect, sel);
				p.setBrush(Qt::NoBrush);
				p.setPen(Theme::Colors::FocusBorder);
				p.drawRect(rowRect.adjusted(0, 0, -1, -1));
			}

			if (r.kind == RowKind::GroupHeader) {
				const QPixmap arrow = Theme::iconPixmap(
					r.expanded ? Theme::IconId::GroupExpanded : Theme::IconId::GroupCollapsed, 12);
				p.drawPixmap(6, y + (h - arrow.height()) / 2, arrow);

				p.setFont(groupFont);
				const bool isArchive = (r.groupName == kArchivedGroupName);
				p.setPen(isArchive ? QColor(0x50, 0x64, 0x78) : Theme::Colors::GroupName);
				const QString label = r.groupName;
				const int nameX = 22;
				p.drawText(nameX, y, vr.width() - nameX - 42, h, Qt::AlignVCenter | Qt::AlignLeft, label);

				const int nameW = p.fontMetrics().horizontalAdvance(label);
				const QString countText = isArchive
					? QStringLiteral("(%1)").arg(r.totalCount)
					: QStringLiteral("%1/%2").arg(r.onlineCount).arg(r.totalCount);
				p.setFont(regularFont);
				p.setPen(Theme::Colors::GroupOnlineCount);
				p.drawText(nameX + nameW + 5, y, 48, h, Qt::AlignVCenter | Qt::AlignLeft, countText);
			} else if (r.kind == RowKind::Contact) {
				int x = _showGroups ? 10 : 6;
				if (r.contact.isForum) {
					const QPixmap subArrow = Theme::iconPixmap(
						r.expanded ? Theme::IconId::GroupExpanded : Theme::IconId::GroupCollapsed, 10);
					p.drawPixmap(x - 2, y + (h - subArrow.height()) / 2, subArrow);
					x += 11;
				}

				const bool flashMsg = (r.contact.hasIncomingFlash || r.contact.unreadCount > 0) && _flashOn;
				const Theme::IconId iconId = flashMsg
					? Theme::IconId::IncomingMessage
					: Theme::statusIconId(r.contact.status);
				const QPixmap ico = Theme::iconPixmap(iconId, 16);
				p.drawPixmap(x, y + (h - ico.height()) / 2, ico);

				p.setFont(r.contact.unreadCount > 0 || r.contact.isForum ? boldFont : regularFont);
				if (selected) {
					p.setPen(Theme::Colors::ContactSelectedText);
				} else if (r.contact.isMuted) {
					p.setPen(QColor(0x66, 0x76, 0x88));
				} else if (r.contact.status == OnlineStatus::Offline) {
					p.setPen(Theme::Colors::ContactOffline);
				} else {
					p.setPen(Theme::Colors::ContactOnline);
				}

				const int textX = x + 20;
				QString name = r.contact.displayName;
				if (r.contact.unreadCount > 0) {
					name = QStringLiteral("%1 (%2)").arg(name).arg(r.contact.unreadCount);
				}
				const QString elided = p.fontMetrics().elidedText(name, Qt::ElideRight, vr.width() - textX - 4);
				p.drawText(textX, y, vr.width() - textX - 4, h, Qt::AlignVCenter | Qt::AlignLeft, elided);
			} else if (r.kind == RowKind::Topic) {
				const int indentX = _showGroups ? 26 : 20;
				const QColor badgeColor = r.topic.iconColor.isValid()
					? r.topic.iconColor
					: QColor(0x35, 0x7E, 0xC9);
				p.setPen(Qt::NoPen);
				p.setBrush(badgeColor);
				p.drawRoundedRect(QRect(indentX, y + 3, 13, 13), 2, 2);
				p.setPen(Qt::white);
				p.setFont(boldFont);
				p.drawText(QRect(indentX, y + 2, 13, 14), Qt::AlignCenter, QStringLiteral("#"));

				p.setFont(r.topic.unreadCount > 0 ? boldFont : regularFont);
				if (selected) {
					p.setPen(Theme::Colors::ContactSelectedText);
				} else if (r.topic.isClosed) {
					p.setPen(QColor(0x80, 0x80, 0x80));
				} else {
					p.setPen(QColor(0x14, 0x3A, 0x62));
				}

				const int textX = indentX + 17;
				QString title = r.topic.title;
				if (r.topic.unreadCount > 0) {
					title = QStringLiteral("%1 (%2)").arg(title).arg(r.topic.unreadCount);
				}
				const QString elided = p.fontMetrics().elidedText(title, Qt::ElideRight, vr.width() - textX - 4);
				p.drawText(textX, y, vr.width() - textX - 4, h, Qt::AlignVCenter | Qt::AlignLeft, elided);
			}
		}
		y += h;
	}
}

void ContactListView::mousePressEvent(QMouseEvent *event) {
	const int idx = rowAtY(event->pos().y());
	if (idx < 0 || idx >= _rows.size()) {
		return;
	}
	_selectedRow = idx;
	const auto &r = _rows[idx];
	if (event->button() == Qt::LeftButton && r.kind == RowKind::GroupHeader) {
		const QString g = r.groupName;
		if (_collapsedGroups.contains(g)) {
			_collapsedGroups.remove(g);
		} else {
			_collapsedGroups.insert(g);
		}
		rebuildRows();
		return;
	}
	if (event->button() == Qt::LeftButton && r.kind == RowKind::Contact && r.contact.isForum) {
		const int arrowEnd = (_showGroups ? 10 : 6) + 14;
		if (event->pos().x() <= arrowEnd) {
			toggleForumNode(r.contact.peerId);
			return;
		}
	}
	viewport()->update();
}

void ContactListView::mouseDoubleClickEvent(QMouseEvent *event) {
	if (event->button() != Qt::LeftButton) {
		return;
	}
	const int idx = rowAtY(event->pos().y());
	if (idx < 0 || idx >= _rows.size()) {
		return;
	}
	const auto &r = _rows[idx];
	if (r.kind == RowKind::Topic) {
		Q_EMIT chatActivated(ChatKey{ r.topic.peerId, r.topic.topicRootId });
	} else if (r.kind == RowKind::Contact) {
		if (r.contact.isForum) {
			toggleForumNode(r.contact.peerId);
		} else {
			Q_EMIT chatActivated(ChatKey{ r.contact.peerId, 0 });
		}
	}
}

void ContactListView::contextMenuEvent(QContextMenuEvent *event) {
	const int idx = rowAtY(event->pos().y());
	if (idx < 0 || idx >= _rows.size() || _rows[idx].kind == RowKind::GroupHeader) {
		return;
	}
	_selectedRow = idx;
	viewport()->update();

	const auto &r = _rows[idx];
	const ContactItem c = r.contact;
	const PeerKey peerId = c.peerId;
	const ChatKey chatKey = (r.kind == RowKind::Topic)
		? ChatKey{ r.topic.peerId, r.topic.topicRootId }
		: ChatKey{ peerId, 0 };

	QMenu menu(this);
	menu.setStyleSheet(Theme::popupMenuStyleSheet());

	if (r.kind == RowKind::Topic) {
		menu.addAction(Theme::icon(Theme::IconId::SendBtn), QStringLiteral("Открыть ветку #%1").arg(r.topic.title), this, [this, chatKey] {
			Q_EMIT chatActivated(chatKey);
		});
		if (r.topic.unreadCount > 0) {
			menu.addAction(Theme::icon(Theme::IconId::OnlineFilter), QStringLiteral("Отметить ветку прочитанной"), this, [this, chatKey] {
				Q_EMIT peerMarkReadRequested(chatKey);
			});
		}
		menu.addSeparator();
		menu.addAction(Theme::icon(Theme::IconId::UserInfo), peerInfoActionLabel(c), this, [this, peerId] {
			Q_EMIT peerDetailsRequested(peerId);
		});
	} else {
		if (c.isForum) {
			const bool exp = _expandedForums.contains(peerId);
			menu.addAction(
				Theme::icon(exp ? Theme::IconId::GroupExpanded : Theme::IconId::GroupCollapsed),
				exp ? QStringLiteral("Свернуть ветки форума") : QStringLiteral("Показать ветки форума"),
				this,
				[this, peerId] { toggleForumNode(peerId); });
		} else {
			menu.addAction(Theme::icon(Theme::IconId::SendBtn), QStringLiteral("Отправить сообщение"), this, [this, chatKey] {
				Q_EMIT chatActivated(chatKey);
			});
		}

		menu.addAction(Theme::icon(Theme::IconId::UserInfo), peerInfoActionLabel(c), this, [this, peerId] {
			Q_EMIT peerDetailsRequested(peerId);
		});
		menu.addAction(Theme::icon(Theme::IconId::History), QStringLiteral("История сообщений"), this, [this, peerId] {
			Q_EMIT peerHistoryRequested(peerId);
		});

		menu.addSeparator();
		if (c.unreadCount > 0) {
			menu.addAction(Theme::icon(Theme::IconId::OnlineFilter), QStringLiteral("Отметить прочитанным"), this, [this, chatKey] {
				Q_EMIT peerMarkReadRequested(chatKey);
			});
		}

		menu.addAction(
			Theme::icon(c.isMuted ? Theme::IconId::SoundToggle : Theme::IconId::SoundMuted),
			c.isMuted ? QStringLiteral("Включить уведомления") : QStringLiteral("Отключить уведомления"),
			this,
			[this, peerId, muted = c.isMuted] {
				Q_EMIT peerMuteToggled(peerId, !muted);
			});

		if (!c.isSelf) {
			menu.addAction(
				Theme::icon(Theme::IconId::GroupsToggle),
				c.isArchived ? QStringLiteral("Вернуть из архива") : QStringLiteral("Переместить в архив"),
				this,
				[this, peerId, archived = c.isArchived] {
					Q_EMIT peerArchiveToggled(peerId, !archived);
				});
		}
	}

	menu.exec(event->globalPos());
}

void ContactListView::resizeEvent(QResizeEvent *event) {
	QAbstractScrollArea::resizeEvent(event);
	updateScrollBar();
}

void ContactListView::keyPressEvent(QKeyEvent *event) {
	if (_rows.isEmpty()) {
		return;
	}
	if (event->key() == Qt::Key_Down) {
		_selectedRow = qMin(_rows.size() - 1, _selectedRow + 1);
		viewport()->update();
	} else if (event->key() == Qt::Key_Up) {
		_selectedRow = qMax(0, _selectedRow - 1);
		viewport()->update();
	} else if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
		&& _selectedRow >= 0 && _selectedRow < _rows.size()) {
		const auto &r = _rows[_selectedRow];
		if (r.kind == RowKind::GroupHeader) {
			const QString g = r.groupName;
			if (_collapsedGroups.contains(g)) _collapsedGroups.remove(g);
			else _collapsedGroups.insert(g);
			rebuildRows();
		} else if (r.kind == RowKind::Topic) {
			Q_EMIT chatActivated(ChatKey{ r.topic.peerId, r.topic.topicRootId });
		} else if (r.contact.isForum) {
			toggleForumNode(r.contact.peerId);
		} else {
			Q_EMIT chatActivated(ChatKey{ r.contact.peerId, 0 });
		}
	} else {
		QAbstractScrollArea::keyPressEvent(event);
	}
}

// --- ContactListWindow (TFRMCL) ---

ContactListWindow::ContactListWindow(IShellBackend *backend, QWidget *parent)
: QWidget(parent, Qt::Window)
, _backend(backend) {
	setupUi();
	setupMenus();
	rebuildList();
	syncStatusControls();
	syncSoundButton();

	_flashTimer = new QTimer(this);
	_flashTimer->setInterval(600);
	connect(_flashTimer, &QTimer::timeout, _listView, &ContactListView::toggleFlashPhase);
	_flashTimer->start();

	if (_backend) {
		connect(_backend, &IShellBackend::contactsChanged, this, &ContactListWindow::rebuildList);
		connect(_backend, &IShellBackend::topicsChanged, this, [this](PeerKey) { rebuildList(); });
		connect(_backend, &IShellBackend::selfStatusChanged, this, [this](OnlineStatus, bool) {
			syncStatusControls();
		});
		connect(_backend, &IShellBackend::soundNotificationsChanged, this, [this](bool) {
			syncSoundButton();
		});
	}
}

void ContactListWindow::setupUi() {
	setObjectName(QStringLiteral("NostalgyContactListWindow"));
	setWindowIcon(Theme::icon(Theme::IconId::AppLogo));
	setWindowTitle(_backend ? _backend->selfUinOrHandle() : QStringLiteral("NostalgyGram"));
	resize(248, 540);
	setMinimumSize(196, 280);
	setFont(Theme::uiFont(8, false));
	Theme::forceLightTitleBar(this);

	setStyleSheet(QStringLiteral(
		"QWidget#NostalgyContactListWindow { background: #F0F0F0; color: #000000; }"
		"QLineEdit { background: #FFFFFF; color: #000000; border: 1px solid #C8C8C8; border-bottom: 2px solid #0067C0; padding: 1px 4px; font-family: 'Tahoma'; font-size: 8pt; }"
	));

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(2, 2, 2, 2);
	root->setSpacing(2);

	// Top toolbar (TFRMCL TopToolBar, 24px)
	auto *topBar = new QHBoxLayout();
	topBar->setContentsMargins(0, 0, 0, 0);
	topBar->setSpacing(1);

	_btnOnlineOnly = new QipToolButton(this);
	_btnOnlineOnly->setCheckable(true);
	_btnOnlineOnly->setChecked(false); // Show all chats/contacts by default; click to filter online only
	_btnOnlineOnly->setIcon(Theme::icon(Theme::IconId::OnlineFilter));
	_btnOnlineOnly->setToolTip(QStringLiteral("Фильтр: показать только в сети / всех"));
	connect(_btnOnlineOnly, &QToolButton::toggled, this, [this](bool) { rebuildList(); });
	topBar->addWidget(_btnOnlineOnly);

	_btnGroups = new QipToolButton(this);
	_btnGroups->setCheckable(true);
	_btnGroups->setChecked(true);
	_btnGroups->setIcon(Theme::icon(Theme::IconId::GroupsToggle));
	_btnGroups->setToolTip(QStringLiteral("Показать/скрыть группы"));
	connect(_btnGroups, &QToolButton::toggled, this, [this](bool) { rebuildList(); });
	topBar->addWidget(_btnGroups);

	_btnSounds = new QipToolButton(this);
	_btnSounds->setCheckable(true);
	_btnSounds->setChecked(true);
	_btnSounds->setIcon(Theme::icon(Theme::IconId::SoundToggle));
	_btnSounds->setToolTip(QStringLiteral("Вкл/выкл звуки уведомлений"));
	connect(_btnSounds, &QToolButton::toggled, this, [this](bool on) {
		_btnSounds->setIcon(Theme::icon(on ? Theme::IconId::SoundToggle : Theme::IconId::SoundMuted));
		if (_backend && _backend->soundNotificationsEnabled() != on) {
			_backend->setSoundNotificationsEnabled(on);
		}
	});
	topBar->addWidget(_btnSounds);

	_btnPrivacyTop = new QipToolButton(this);
	_btnPrivacyTop->setIcon(Theme::icon(Theme::IconId::PrivacyList));
	_btnPrivacyTop->setToolTip(QStringLiteral("Списки приватности / Ghost Mode"));
	connect(_btnPrivacyTop, &QToolButton::clicked, this, [this] {
		if (_privacyMenu) {
			_privacyMenu->exec(_btnPrivacyTop->mapToGlobal(QPoint(0, _btnPrivacyTop->height())));
		}
	});
	topBar->addWidget(_btnPrivacyTop);

	_btnHistory = new QipToolButton(this);
	_btnHistory->setIcon(Theme::icon(Theme::IconId::History));
	_btnHistory->setToolTip(QStringLiteral("История сообщений"));
	connect(_btnHistory, &QToolButton::clicked, this, [this] { Q_EMIT historyRequested(0); });
	topBar->addWidget(_btnHistory);

	_btnPrefs = new QipToolButton(this);
	_btnPrefs->setIcon(Theme::icon(Theme::IconId::Preferences));
	_btnPrefs->setToolTip(QStringLiteral("Настройки NostalgyGram"));
	connect(_btnPrefs, &QToolButton::clicked, this, &ContactListWindow::preferencesRequested);
	topBar->addWidget(_btnPrefs);

	_btnSearch = new QipToolButton(this);
	_btnSearch->setCheckable(true);
	_btnSearch->setIcon(Theme::icon(Theme::IconId::Search));
	_btnSearch->setToolTip(QStringLiteral("Быстрый поиск контакта"));
	connect(_btnSearch, &QToolButton::toggled, this, &ContactListWindow::setSearchBarVisible);
	topBar->addWidget(_btnSearch);

	topBar->addStretch(1);
	root->addLayout(topBar);

	// Collapsible inline search panel (PanelSearchBase, 24px)
	_searchPanel = new QWidget(this);
	auto *searchLay = new QHBoxLayout(_searchPanel);
	searchLay->setContentsMargins(0, 0, 0, 0);
	searchLay->setSpacing(2);
	_searchEdit = new QLineEdit(_searchPanel);
	_searchEdit->setFixedHeight(22);
	_searchEdit->setPlaceholderText(QStringLiteral("Поиск контакта или ветки..."));
	connect(_searchEdit, &QLineEdit::textChanged, this, [this](const QString &) { rebuildList(); });
	searchLay->addWidget(_searchEdit, 1);

	auto *btnHideSearch = new QipToolButton(_searchPanel);
	btnHideSearch->setIcon(Theme::icon(Theme::IconId::GroupExpanded));
	btnHideSearch->setToolTip(QStringLiteral("Скрыть поиск"));
	connect(btnHideSearch, &QToolButton::clicked, this, [this] {
		_searchEdit->clear();
		_btnSearch->setChecked(false);
	});
	searchLay->addWidget(btnHideSearch);
	_searchPanel->setVisible(false);
	root->addWidget(_searchPanel);

	// Contact List Tree (TVirtualDrawTree equivalent)
	_listView = new ContactListView(this);
	connect(_listView, &ContactListView::chatActivated, this, &ContactListWindow::openChatRequested);
	connect(_listView, &ContactListView::forumTopicsRequested, this, [this](PeerKey peerId) {
		if (_backend) _backend->requestTopics(peerId);
	});
	connect(_listView, &ContactListView::peerDetailsRequested, this, &ContactListWindow::userDetailsRequested);
	connect(_listView, &ContactListView::peerHistoryRequested, this, &ContactListWindow::historyRequested);
	connect(_listView, &ContactListView::peerArchiveToggled, this, [this](PeerKey peerId, bool archived) {
		if (_backend) _backend->setChatArchived(peerId, archived);
	});
	connect(_listView, &ContactListView::peerMuteToggled, this, [this](PeerKey peerId, bool muted) {
		if (_backend) _backend->setChatMuted(peerId, muted);
	});
	connect(_listView, &ContactListView::peerMarkReadRequested, this, [this](const ChatKey &chat) {
		if (_backend) _backend->markChatRead(chat);
	});
	root->addWidget(_listView, 1);

	// Bottom 2-row QIP panel (PanelBottom, 48px)
	auto *bottomRow1 = new QHBoxLayout();
	bottomRow1->setContentsMargins(0, 0, 0, 0);
	bottomRow1->setSpacing(2);

	_btnMainMenu = new QipBarButton(this);
	_btnMainMenu->setIcon(Theme::icon(Theme::IconId::AppLogo));
	_btnMainMenu->setToolTip(QStringLiteral("Главное меню NostalgyGram"));
	connect(_btnMainMenu, &QPushButton::clicked, this, [this] {
		if (_mainMenu) {
			const QSize sz = _mainMenu->sizeHint();
			_mainMenu->exec(_btnMainMenu->mapToGlobal(QPoint(0, -sz.height())));
		}
	});
	bottomRow1->addWidget(_btnMainMenu, 1);

	_btnAddFind = new QipBarButton(this);
	_btnAddFind->setFixedWidth(25);
	_btnAddFind->setIcon(Theme::icon(Theme::IconId::AddContact));
	_btnAddFind->setToolTip(QStringLiteral("Глобальный поиск Telegram (@username, каналы, группы)"));
	connect(_btnAddFind, &QPushButton::clicked, this, &ContactListWindow::globalSearchRequested);
	bottomRow1->addWidget(_btnAddFind);

	_btnSettings = new QipBarButton(this);
	_btnSettings->setFixedWidth(25);
	_btnSettings->setIcon(Theme::icon(Theme::IconId::AboutOrMenu));
	_btnSettings->setToolTip(QStringLiteral("Настройки NostalgyGram"));
	connect(_btnSettings, &QPushButton::clicked, this, &ContactListWindow::preferencesRequested);
	bottomRow1->addWidget(_btnSettings);
	root->addLayout(bottomRow1);

	auto *bottomRow2 = new QHBoxLayout();
	bottomRow2->setContentsMargins(0, 0, 0, 0);
	bottomRow2->setSpacing(2);

	_btnStatus = new QipBarButton(this);
	_btnStatus->setToolTip(QStringLiteral("Выбрать статус"));
	connect(_btnStatus, &QPushButton::clicked, this, [this] {
		if (_statusMenu) {
			const QSize sz = _statusMenu->sizeHint();
			_statusMenu->exec(_btnStatus->mapToGlobal(QPoint(0, -sz.height())));
		}
	});
	bottomRow2->addWidget(_btnStatus, 1);

	_btnPrivacyEye = new QipBarButton(this);
	_btnPrivacyEye->setFixedWidth(25);
	_btnPrivacyEye->setToolTip(QStringLiteral("Режим приватности / Ghost Mode"));
	connect(_btnPrivacyEye, &QPushButton::clicked, this, [this] {
		if (_privacyMenu) {
			const QSize sz = _privacyMenu->sizeHint();
			_privacyMenu->exec(_btnPrivacyEye->mapToGlobal(QPoint(0, -sz.height())));
		}
	});
	bottomRow2->addWidget(_btnPrivacyEye);
	root->addLayout(bottomRow2);
}

void ContactListWindow::setupMenus() {
	const QString style = Theme::popupMenuStyleSheet();
	const bool live = (_backend && _backend->isLiveTelegram());

	_mainMenu = new QMenu(this);
	_mainMenu->setStyleSheet(style);
	_mainMenu->addAction(Theme::icon(Theme::IconId::SendBtn), QStringLiteral("Saved Messages (Избранное)"), this, [this] {
		if (_backend && _backend->selfPeerId() != 0) {
			Q_EMIT openChatRequested(ChatKey{ _backend->selfPeerId(), 0 });
		}
	});
	_mainMenu->addAction(Theme::icon(Theme::IconId::GroupsToggle), QStringLiteral("Архив чатов"), this, &ContactListWindow::revealArchivedGroup);
	_mainMenu->addAction(Theme::icon(Theme::IconId::AddContact), QStringLiteral("Глобальный поиск Telegram..."), this, &ContactListWindow::globalSearchRequested);
	_mainMenu->addSeparator();
	_mainMenu->addAction(Theme::icon(Theme::IconId::ModeToggle), QStringLiteral("Переключить режим окон (Вкладки / Отдельные)"), this, &ContactListWindow::toggleChatModeRequested);
	_mainMenu->addAction(Theme::icon(Theme::IconId::History), QStringLiteral("История сообщений"), this, [this] { Q_EMIT historyRequested(0); });
	if (!live) {
		_mainMenu->addSeparator();
		_mainMenu->addAction(Theme::icon(Theme::IconId::IncomingMessage), QStringLiteral("Показать тест-уведомление"), this, &ContactListWindow::showDemoPopupRequested);
		_mainMenu->addAction(Theme::icon(Theme::IconId::UserInfo), QStringLiteral("Окно входа (QR / Телефон)"), this, &ContactListWindow::loginPreviewRequested);
	}
	_mainMenu->addSeparator();
	_mainMenu->addAction(Theme::icon(Theme::IconId::Smiley), QStringLiteral("Смайлы Kolobok и звуки QIP..."), this, &ContactListWindow::packSetupRequested);
	_mainMenu->addAction(Theme::icon(Theme::IconId::Preferences), QStringLiteral("Настройки NostalgyGram..."), this, &ContactListWindow::preferencesRequested);
	_mainMenu->addAction(Theme::icon(Theme::IconId::AppLogo), QStringLiteral("Проверить обновления..."), this, &ContactListWindow::checkUpdatesRequested);
	_mainMenu->addAction(Theme::icon(Theme::IconId::AboutOrMenu), QStringLiteral("Нативные настройки Telegram..."), this, [this] {
		if (_backend) _backend->openNativeSettings();
	});
	_mainMenu->addSeparator();
	_mainMenu->addAction(Theme::icon(Theme::IconId::CloseBtn), QStringLiteral("Выход"), this, &ContactListWindow::quitRequested);

	_statusMenu = new QMenu(this);
	_statusMenu->setStyleSheet(style);
	const QVector<OnlineStatus> group1 = {
		OnlineStatus::FreeForChat,
		OnlineStatus::Away,
		OnlineStatus::NotAvailable,
		OnlineStatus::Occupied,
		OnlineStatus::DoNotDisturb,
	};
	for (auto st : group1) {
		_statusMenu->addAction(Theme::icon(Theme::statusIconId(st)), Theme::statusLabelRu(st), this, [this, st] {
			if (_backend) _backend->setSelfStatus(st);
		});
	}
	_statusMenu->addSeparator();
	const QVector<OnlineStatus> group2 = {
		OnlineStatus::Online,
		OnlineStatus::Invisible,
		OnlineStatus::InvisibleForAll,
	};
	for (auto st : group2) {
		_statusMenu->addAction(Theme::icon(Theme::statusIconId(st)), Theme::statusLabelRu(st), this, [this, st] {
			if (_backend) _backend->setSelfStatus(st);
		});
	}
	_statusMenu->addSeparator();
	_statusMenu->addAction(Theme::icon(Theme::IconId::StatusOffline), Theme::statusLabelRu(OnlineStatus::Offline), this, [this] {
		if (_backend) _backend->setSelfStatus(OnlineStatus::Offline);
	});

	_privacyMenu = new QMenu(this);
	_privacyMenu->setStyleSheet(style);
	_privacyMenu->addAction(Theme::icon(Theme::IconId::PrivacyEyeNormal), QStringLiteral("Обычный режим (Онлайн)"), this, [this] {
		if (_backend) _backend->setSelfStatus(OnlineStatus::Online);
	});
	_privacyMenu->addAction(Theme::icon(Theme::IconId::PrivacyEyeGhost), QStringLiteral("Ghost Mode (Невидимый)"), this, [this] {
		if (_backend) _backend->setSelfStatus(OnlineStatus::Invisible);
	});
	_privacyMenu->addAction(Theme::icon(Theme::IconId::StatusInvisibleAll), QStringLiteral("Строгий Ghost Mode (Невидимый для всех)"), this, [this] {
		if (_backend) _backend->setSelfStatus(OnlineStatus::InvisibleForAll);
	});
}

void ContactListWindow::syncStatusControls() {
	if (!_backend) {
		return;
	}
	const auto st = _backend->selfStatus();
	const bool ghost = _backend->ghostModeActive();

	const QString title = ghost
		? QStringLiteral("%1 [Ghost]").arg(_backend->selfUinOrHandle())
		: _backend->selfUinOrHandle();
	setWindowTitle(title);

	_btnStatus->setIcon(Theme::icon(Theme::statusIconId(st)));
	_btnStatus->setText(Theme::statusLabelRu(st));
	_btnPrivacyEye->setIcon(Theme::icon(ghost ? Theme::IconId::PrivacyEyeGhost : Theme::IconId::PrivacyEyeNormal));
}

void ContactListWindow::syncSoundButton() {
	if (!_backend || !_btnSounds) return;
	const bool on = _backend->soundNotificationsEnabled();
	_btnSounds->blockSignals(true);
	_btnSounds->setChecked(on);
	_btnSounds->setIcon(Theme::icon(on ? Theme::IconId::SoundToggle : Theme::IconId::SoundMuted));
	_btnSounds->blockSignals(false);
}

void ContactListWindow::rebuildList() {
	if (!_backend) {
		return;
	}
	const auto all = _backend->contacts();
	QHash<PeerKey, QVector<TopicItem>> topicsMap;
	for (const auto &c : all) {
		if (c.isForum) {
			topicsMap.insert(c.peerId, _backend->topics(c.peerId));
		}
	}
	const bool showOffline = !_btnOnlineOnly->isChecked();
	const bool showGroups = _btnGroups->isChecked();
	_listView->setContacts(all, topicsMap, showOffline, showGroups, _searchEdit->text());
}

void ContactListWindow::setSearchBarVisible(bool visible) {
	_searchPanel->setVisible(visible);
	if (visible) {
		_searchEdit->setFocus();
	}
}

void ContactListWindow::selectPeer(PeerKey peerId) {
	_listView->selectPeer(peerId);
}

void ContactListWindow::setShowOffline(bool show) {
	_btnOnlineOnly->setChecked(!show);
}

void ContactListWindow::revealArchivedGroup() {
	if (!_btnGroups->isChecked()) {
		_btnGroups->setChecked(true);
	}
	_listView->expandAndScrollToGroup(kArchivedGroupName);
}

void ContactListWindow::refreshThemeIcons() {
	setWindowIcon(Theme::icon(Theme::IconId::AppLogo));
	if (_btnOnlineOnly) _btnOnlineOnly->setIcon(Theme::icon(Theme::IconId::OnlineFilter));
	if (_btnGroups) _btnGroups->setIcon(Theme::icon(Theme::IconId::GroupsToggle));
	if (_btnPrivacyTop) _btnPrivacyTop->setIcon(Theme::icon(Theme::IconId::PrivacyList));
	if (_btnHistory) _btnHistory->setIcon(Theme::icon(Theme::IconId::History));
	if (_btnPrefs) _btnPrefs->setIcon(Theme::icon(Theme::IconId::Preferences));
	if (_btnSearch) _btnSearch->setIcon(Theme::icon(Theme::IconId::Search));
	if (_btnMainMenu) _btnMainMenu->setIcon(Theme::icon(Theme::IconId::AppLogo));
	if (_btnAddFind) _btnAddFind->setIcon(Theme::icon(Theme::IconId::AddContact));
	if (_btnSettings) _btnSettings->setIcon(Theme::icon(Theme::IconId::AboutOrMenu));
	syncSoundButton();
	syncStatusControls();
	rebuildList();
	update();
}

void ContactListWindow::setForumExpandedForPreview(PeerKey peerId, bool expanded) {
	_listView->setForumExpanded(peerId, expanded);
}

void ContactListWindow::resizeEvent(QResizeEvent *event) {
	QWidget::resizeEvent(event);
	if (isVisible() && !isMinimized() && !isMaximized()) {
		Q_EMIT windowResized(size());
	}
}

} // namespace Nostalgy
