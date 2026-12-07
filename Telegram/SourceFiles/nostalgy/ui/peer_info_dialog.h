#pragma once

#include "nostalgy/model/types.h"

#include <QtCore/QHash>
#include <QtCore/QSet>
#include <QtWidgets/QDialog>

class QLabel;
class QListWidget;
class QStackedWidget;
class QVBoxLayout;

namespace Nostalgy {

class IShellBackend;
class QipActionButton;

// Modern Telegram profile dialog in classic QIP 2005 style.
// Adapts tabs and title for Users/Bots ("Информация о контакте"),
// Groups/Forums ("Информация о группе"), and Channels ("Информация о канале").
class PeerInfoDialog : public QDialog {
	Q_OBJECT

public:
	PeerInfoDialog(PeerKey peerId, IShellBackend *backend, QWidget *parent = nullptr);
	~PeerInfoDialog() override = default;

	void selectTabByTitle(const QString &title);
	void selectTabIndex(int index);

Q_SIGNALS:
	void openChatRequested(const ChatKey &chat);
	void openPeerInfoRequested(PeerKey peerId);
	void goToMessageRequested(const ChatKey &chat, MessageKey msgId);

private:
	enum class PageKind {
		ProfileOverview,
		Members,
		Topics,
		SharedPhotos,
		SharedVideos,
		SharedFiles,
		SharedVoice,
		SharedLinks,
		SharedGifs,
		Gifts,
	};

	struct TabEntry {
		PageKind kind;
		QString title;
		QWidget *widget = nullptr;
	};

	void setupUi();
	void buildTabsForPeer();
	QWidget *buildOverviewPage();
	QWidget *buildMediaGridPage(SharedMediaCategory category);
	QWidget *buildMediaListPage(SharedMediaCategory category);
	QWidget *buildLinksPage();
	QWidget *buildMembersPage();
	QWidget *buildTopicsPage();
	QWidget *buildGiftsPage();

	void refreshOverview();
	void refreshActionButtons();
	void refreshTopicsList();
	void onTabSelected(int row);

	void populateSharedMedia(SharedMediaCategory category, const QVector<MessageItem> &items);
	void populateMembers(const QVector<PeerMemberItem> &members);
	void populateGifts(const QVector<GiftItem> &gifts);
	void showMediaContextMenu(QListWidget *list, SharedMediaCategory category, const QPoint &pos);

	PeerKey _peerId = 0;
	IShellBackend *_backend = nullptr;
	ContactItem _contact;

	QLabel *_avatarBox = nullptr;
	QListWidget *_navList = nullptr;
	QStackedWidget *_pages = nullptr;
	QVector<TabEntry> _tabs;
	QSet<int> _requestedPages;

	// Overview labels refreshed when full peer info arrives
	QVBoxLayout *_overviewLay = nullptr;

	// Dynamic content lists per tab
	QHash<int, QListWidget*> _mediaLists; // key = static_cast<int>(SharedMediaCategory)
	QListWidget *_linksList = nullptr;
	QListWidget *_membersList = nullptr;
	QListWidget *_topicsList = nullptr;
	QListWidget *_giftsList = nullptr;
	QLabel *_membersStatus = nullptr;
	QLabel *_giftsStatus = nullptr;

	// Bottom action buttons
	QipActionButton *_btnWrite = nullptr;
	QipActionButton *_btnMute = nullptr;
	QipActionButton *_btnArchive = nullptr;
};

} // namespace Nostalgy
