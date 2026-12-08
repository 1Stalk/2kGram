#pragma once

#include "nostalgy/model/types.h"

#include <QtCore/QHash>
#include <QtCore/QSet>
#include <QtWidgets/QAbstractScrollArea>
#include <QtWidgets/QWidget>

class QLineEdit;
class QMenu;
class QTimer;

namespace Nostalgy {

class IShellBackend;
class QipBarButton;
class QipToolButton;

class ContactListView : public QAbstractScrollArea {
	Q_OBJECT

public:
	enum class RowKind {
		GroupHeader,
		Contact,
		Topic,
	};

	struct Row {
		RowKind kind = RowKind::Contact;
		QString groupName;
		int onlineCount = 0;
		int totalCount = 0;
		bool expanded = true;
		ContactItem contact;
		TopicItem topic;
	};

	explicit ContactListView(QWidget *parent = nullptr);

	void setContacts(
		const QVector<ContactItem> &contacts,
		const QHash<PeerKey, QVector<TopicItem>> &topicsByPeer,
		bool showOffline,
		bool showGroups,
		const QString &filter);
	void selectPeer(PeerKey peerId);
	void expandAndScrollToGroup(const QString &groupName);
	void setForumExpanded(PeerKey peerId, bool expanded);
	void toggleFlashPhase();

Q_SIGNALS:
	void chatActivated(const ChatKey &chat);
	void forumTopicsRequested(PeerKey peerId);
	void peerDetailsRequested(PeerKey peerId);
	void peerHistoryRequested(PeerKey peerId);
	void peerArchiveToggled(PeerKey peerId, bool archived);
	void peerMuteToggled(PeerKey peerId, bool muted);
	void peerMarkReadRequested(const ChatKey &chat);

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;

private:
	void rebuildRows();
	void updateScrollBar();
	int rowAtY(int y) const;
	int rowHeight(const Row &r) const;
	void toggleForumNode(PeerKey peerId);

	QVector<ContactItem> _allContacts;
	QHash<PeerKey, QVector<TopicItem>> _topicsByPeer;
	bool _showOffline = true;
	bool _showGroups = true;
	QString _filter;
	QSet<QString> _collapsedGroups;
	QSet<PeerKey> _expandedForums;
	QVector<Row> _rows;
	int _selectedRow = -1;
	bool _flashOn = true;
};

class ContactListWindow : public QWidget {
	Q_OBJECT

public:
	explicit ContactListWindow(IShellBackend *backend, QWidget *parent = nullptr);
	~ContactListWindow() override = default;

	void rebuildList();
	void setSearchBarVisible(bool visible);
	void selectPeer(PeerKey peerId);
	void setShowOffline(bool show);
	void revealArchivedGroup();
	void refreshThemeIcons();
	void setForumExpandedForPreview(PeerKey peerId, bool expanded);

Q_SIGNALS:
	void openChatRequested(const ChatKey &chat);
	void userDetailsRequested(PeerKey peerId);
	void historyRequested(PeerKey peerId);
	void globalSearchRequested();
	void preferencesRequested();
	void packSetupRequested();
	void checkUpdatesRequested();
	void loginPreviewRequested();
	void toggleChatModeRequested();
	void showDemoPopupRequested();
	void quitRequested();
	void windowResized(const QSize &size);

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	void setupUi();
	void setupMenus();
	void syncStatusControls();
	void syncSoundButton();

	IShellBackend *_backend = nullptr;
	QipToolButton *_btnOnlineOnly = nullptr;
	QipToolButton *_btnGroups = nullptr;
	QipToolButton *_btnSounds = nullptr;
	QipToolButton *_btnPrivacyTop = nullptr;
	QipToolButton *_btnHistory = nullptr;
	QipToolButton *_btnPrefs = nullptr;
	QipToolButton *_btnSearch = nullptr;

	QWidget *_searchPanel = nullptr;
	QLineEdit *_searchEdit = nullptr;

	ContactListView *_listView = nullptr;

	QipBarButton *_btnMainMenu = nullptr;
	QipBarButton *_btnAddFind = nullptr;
	QipBarButton *_btnSettings = nullptr;
	QipBarButton *_btnStatus = nullptr;
	QipBarButton *_btnPrivacyEye = nullptr;

	QMenu *_mainMenu = nullptr;
	QMenu *_statusMenu = nullptr;
	QMenu *_privacyMenu = nullptr;
	QTimer *_flashTimer = nullptr;
};

} // namespace Nostalgy
