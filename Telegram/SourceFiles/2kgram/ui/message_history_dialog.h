#pragma once

#include "2kgram/model/types.h"

#include <QtCore/QHash>
#include <QtCore/QMap>
#include <QtWidgets/QDialog>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QRadioButton;

namespace Gram2k {

class IShellBackend;
class QipGradientTextBrowser;
class QipScrollDownButton;
class SmileyManager;

// Classic QIP 2010 Message History & Server-Side Search dialog
// Independent from live ChatPaneWidget so scrolling/searching history never moves the chat window.
class MessageHistoryDialog : public QDialog {
	Q_OBJECT

public:
	explicit MessageHistoryDialog(
		IShellBackend *backend,
		PeerKey initialPeer = 0,
		QWidget *parent = nullptr,
		const SmileyManager *smilies = nullptr,
		bool renderUnicodeAsKolobok = true);
	~MessageHistoryDialog() override = default;

	void selectPeer(PeerKey peerId);
	void focusSearchInput();

Q_SIGNALS:
	void jumpToChatMessageRequested(PeerKey peerId, MessageKey msgId);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void setupUi();
	void populateContacts();
	void loadInitialHistory();
	void loadOlderHistorySlice();
	void renderCurrentMessages(bool scrollToBottomAfter, MessageKey jumpToMsgId = 0);
	void findNext();
	void startServerSearch(const QString &query);
	void requestNextSearchPage();
	void navigateToMatch(int index);
	void resetSearchState();
	[[nodiscard]] bool matchesClientFilter(const MessageItem &m, const QString &needle) const;
	void saveHistoryToFile();
	void repositionScrollDownButton();
	void updateScrollDownButtonVisibility();
	void setLoadingIndicatorVisible(bool visible, const QString &text = QString());
	void scrollToBottom();
	void showHistoryContextMenu(const QPoint &pos);
	[[nodiscard]] MessageKey messageIdAtDocPosition(int docPos) const;
	[[nodiscard]] bool findTopVisibleMessageAnchor(MessageKey *msgIdOut, qreal *viewportOffsetOut) const;
	[[nodiscard]] bool findMessageBlockTopY(MessageKey msgId, qreal *topYOut) const;

	IShellBackend *_backend = nullptr;
	const SmileyManager *_smilies = nullptr;
	bool _renderUnicodeAsKolobok = true;
	PeerKey _currentPeer = 0;
	bool _reloadingHistory = false;
	bool _userScrolledDuringRestore = false;

	// Independent history buffer (oldest -> newest)
	QMap<MessageKey, MessageItem> _messages;
	QHash<MessageKey, MessageItem> _renderedMessages;
	MessageKey _lastOldestMsgId = 0;
	MessageKey _highlightedMsgId = 0;
	int _activeHistoryReqId = 0;
	int _activeAroundReqId = 0;
	bool _loadingHistory = false;
	bool _hasMoreOlder = true;

	// Server-side per-chat search state (matches ordered newest -> oldest)
	QString _activeSearchQuery;
	bool _activeSearchCaseSensitive = false;
	bool _activeSearchWholeWord = false;
	bool _activeSearchOnlyDeleted = false;
	int _activeSearchReqId = 0;
	int _searchServerTotal = 0;
	bool _searchHasMore = false;
	bool _searchInFlight = false;
	bool _searchAdvanceAfterPage = false;
	int _searchEmptyPageRetries = 0;
	MessageKey _searchLastServerOffset = 0;
	QVector<MessageItem> _searchMatches;
	int _currentMatchIndex = -1;

	QLineEdit *_contactFilter = nullptr;
	QCheckBox *_cbOnlyDeleted = nullptr;
	QListWidget *_contactList = nullptr;

	QCheckBox *_cbWholeWord = nullptr;
	QCheckBox *_cbCaseSensitive = nullptr;
	QRadioButton *_rbUp = nullptr;
	QRadioButton *_rbDown = nullptr;
	QLineEdit *_searchEdit = nullptr;
	QLabel *_searchStatus = nullptr;

	QipGradientTextBrowser *_historyView = nullptr;
	QipScrollDownButton *_scrollDownBtn = nullptr;
	QLabel *_loadingLabel = nullptr;
	QLabel *_countLabel = nullptr;
};

} // namespace Gram2k
