#pragma once

#include "2kgram/model/types.h"

#include <QtCore/QHash>
#include <QtCore/QPointer>
#include <QtCore/QSet>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QTextBrowser>
#include <QtWidgets/QWidget>
#include <functional>
#include <optional>

class QCheckBox;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QMimeData;
class QScrollArea;
class QStackedWidget;
class QTimer;

namespace Gram2k {

class IShellBackend;
class QipActionButton;
class QipScrollDownButton;
class QipToolButton;
class SmileyManager;
class SmileyPickerPopup;

class QipGradientTextBrowser : public QTextBrowser {
	Q_OBJECT

public:
	explicit QipGradientTextBrowser(QWidget *parent = nullptr);

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;

private:
	QString _pressedActionHref;
};

class QipGradientPlainTextEdit : public QPlainTextEdit {
	Q_OBJECT

public:
	explicit QipGradientPlainTextEdit(QWidget *parent = nullptr);
	void setMimePasteHandler(std::function<bool(const QMimeData *)> handler);

protected:
	void paintEvent(QPaintEvent *event) override;
	bool canInsertFromMimeData(const QMimeData *source) const override;
	void insertFromMimeData(const QMimeData *source) override;

private:
	std::function<bool(const QMimeData *)> _mimePasteHandler;
};

// Classic QIP 2005 chat tab strip with red [x] on active tab
class QipChatTabBar : public QWidget {
	Q_OBJECT

public:
	struct TabEntry {
		ChatKey chat;
		QString title;
		OnlineStatus status = OnlineStatus::Online;
		bool hasUnread = false;
	};

	explicit QipChatTabBar(QWidget *parent = nullptr);

	void setTabs(const QVector<TabEntry> &tabs, const ChatKey &activeChat);

Q_SIGNALS:
	void tabSelected(const ChatKey &chat);
	void tabCloseRequested(const ChatKey &chat);

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void leaveEvent(QEvent *event) override;

private:
	struct TabLayout {
		QRect rect;
		QRect closeRect;
	};
	QVector<TabLayout> computeLayouts() const;

	QVector<TabEntry> _tabs;
	ChatKey _activeChat;
	int _hoverTab = -1;
};

// Reusable conversation interior (shared by Separate and Tabbed modes)
class ChatPaneWidget : public QWidget {
	Q_OBJECT

public:
	ChatPaneWidget(const ChatKey &chat, IShellBackend *backend, QWidget *parent = nullptr);
	~ChatPaneWidget() override;

	[[nodiscard]] ChatKey chatKey() const { return _chat; }
	[[nodiscard]] PeerKey peerId() const { return _chat.peerId; }
	void setCompactMode(bool compact);
	void setSendOnEnter(bool sendOnEnter);
	void setSmileyManager(SmileyManager *smilies);
	void setSmileyOptions(bool convertOnSend, bool renderUnicodeAsKolobok);
	void setWindowModeIcon(ChatWindowMode mode);
	void reloadMessages();
	void jumpToMessage(MessageKey msgId);
	void setPendingReply(const ReplyQuote &reply);
	void clearPendingReply();
	void stageFiles(const QStringList &filePaths, std::optional<bool> preferCompress = std::nullopt);
	void stagePendingAttachment(const PendingAttachment &attachment, std::optional<bool> preferCompress = std::nullopt);
	void clearPendingAttachments();
	bool handleMimePaste(const QMimeData *mime);
	void setTypingText(const QString &text);
	void focusInput();

Q_SIGNALS:
	void closeRequested(const ChatKey &chat);
	void userDetailsRequested(PeerKey peerId);
	void historyRequested(PeerKey peerId);
	void historySearchRequested(PeerKey peerId);
	void preferencesRequested();
	void switchTopicRequested(const ChatKey &nextChat);
	void toggleWindowModeRequested();
	void toggleCompactModeRequested();
	void setupPackRequested();

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;
	void showEvent(QShowEvent *event) override;
	void hideEvent(QHideEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragMoveEvent(QDragMoveEvent *event) override;
	void dragLeaveEvent(QDragLeaveEvent *event) override;
	void dropEvent(QDropEvent *event) override;

private:
	void setupUi();
	void updateHeader();
	void refreshTopicSelector();
	void appendMessageHtml(const MessageItem &msg);
	void sendCurrentInput();
	void quoteSelectionOrCursor(bool allowEmptyQuote);
	void showHistoryContextMenu(const QPoint &pos);
	[[nodiscard]] MessageKey messageIdAtDocPosition(int docPos) const;
	[[nodiscard]] bool findTopVisibleMessageAnchor(MessageKey *msgIdOut, qreal *viewportOffsetOut) const;
	[[nodiscard]] bool findMessageBlockTopY(MessageKey msgId, qreal *topYOut) const;
	void setLoadingOlderIndicatorVisible(bool visible);
	void updateReplyBanner();
	void updateAttachmentsStrip();
	void removePendingAttachmentAt(int index);
	void setDropOverlayVisible(bool visible);
	[[nodiscard]] bool canAcceptAttachments() const;
	[[nodiscard]] bool handleDragEnterOrMove(QDragMoveEvent *event);
	[[nodiscard]] bool handleDropMime(const QMimeData *mime);
	void showSmileyPopup();
	void showAttachMenu();
	void saveHistoryToFile();
	void repositionScrollDownButton();
	void updateScrollDownButtonVisibility();
	void scrollToBottom();
	void showCopyToast(const QString &text = QStringLiteral("✓ Скопировано в буфер обмена"));
	void updateAnimatorAttachment(bool wantActive);
	void onSmileyFrameTick(const QSet<QString> &changedIds);

	ChatKey _chat;
	IShellBackend *_backend = nullptr;
	SmileyManager *_smilies = nullptr;
	bool _compact = false;
	bool _sendOnEnter = true;
	bool _convertSmiliesToEmojiOnSend = true;
	bool _renderEmojiAsKolobok = true;
	bool _animatorAcquired = false;
	bool _reloadingHistory = false;
	bool _updatingTopicCombo = false;
	MessageKey _lastOldestMsgId = 0;
	MessageKey _highlightedMsgId = 0;
	MessageKey _pendingJumpMsgId = 0;
	QVector<MessageKey> _renderedOrder;
	bool _userScrolledDuringRestore = false;
	bool _hasUserScrolled = false;
	bool _initialPinToBottom = true;
	ReplyQuote _pendingReply;
	QVector<PendingAttachment> _pendingAttachments;
	bool _compressPendingMedia = true;
	QHash<MessageKey, MessageItem> _renderedMessages;
	QSet<QString> _activeSmileyIds;
	QPointer<SmileyPickerPopup> _smileyPopup;

	QWidget *_topHeader = nullptr;
	QLabel *_avatarLabel = nullptr;
	QLabel *_nameField = nullptr;
	QLabel *_handleField = nullptr;
	QLabel *_statusLine = nullptr;
	QComboBox *_topicCombo = nullptr;
	QipToolButton *_btnUserInfo = nullptr;
	QipToolButton *_btnModeToggle = nullptr;

	QipGradientTextBrowser *_historyView = nullptr;
	QipScrollDownButton *_scrollDownBtn = nullptr;
	QLabel *_loadingOlderLabel = nullptr;
	QLabel *_copyToastLabel = nullptr;
	QTimer *_copyToastTimer = nullptr;

	QWidget *_inputContainer = nullptr;
	QWidget *_replyBanner = nullptr;
	QLabel *_replyBannerLabel = nullptr;
	QWidget *_attachStrip = nullptr;
	QLabel *_attachSummaryLabel = nullptr;
	QCheckBox *_cbCompressMedia = nullptr;
	QScrollArea *_attachScroll = nullptr;
	QWidget *_attachChipsHost = nullptr;
	QHBoxLayout *_attachChipsLayout = nullptr;
	QLabel *_dropOverlayLabel = nullptr;
	QWidget *_readOnlyBanner = nullptr;
	QipActionButton *_btnChannelMute = nullptr;

	QLabel *_charCountLabel = nullptr;
	QLabel *_typingBar = nullptr;
	QipToolButton *_btnSmiley = nullptr;
	QipToolButton *_btnQuote = nullptr;
	QipToolButton *_btnCompactToggle = nullptr;

	QipGradientPlainTextEdit *_inputEdit = nullptr;

	QWidget *_bottomBar = nullptr;
	QipActionButton *_closeButton = nullptr;
	QipToolButton *_btnAttach = nullptr;
	QipActionButton *_sendButton = nullptr;
};

// ChatWindow supports both Separate mode (1 chat, no tabs) and Tabbed mode (multi-chat QipChatTabBar)
class ChatWindow : public QWidget {
	Q_OBJECT

public:
	ChatWindow(IShellBackend *backend, ChatWindowMode mode, QWidget *parent = nullptr);
	~ChatWindow() override = default;

	[[nodiscard]] ChatWindowMode mode() const { return _mode; }
	[[nodiscard]] bool isCompact() const { return _compact; }
	[[nodiscard]] ChatKey activeChatKey() const { return _activeChat; }
	[[nodiscard]] QVector<ChatKey> openChatKeys() const { return _chatOrder; }

	void setMode(ChatWindowMode mode);
	void setCompactMode(bool compact);
	void setSendOnEnter(bool sendOnEnter);
	void setSmileyManager(SmileyManager *smilies);
	void setSmileyOptions(bool convertOnSend, bool renderUnicodeAsKolobok);
	void addOrSelectChat(const ChatKey &chat);
	void jumpToMessage(const ChatKey &chat, MessageKey msgId);
	[[nodiscard]] ChatPaneWidget *activePane() const;
	void removeChat(const ChatKey &chat);

Q_SIGNALS:
	void toggleWindowModeRequested();
	void compactModeChanged(bool compact);
	void userDetailsRequested(PeerKey peerId);
	void historyRequested(PeerKey peerId);
	void historySearchRequested(PeerKey peerId);
	void preferencesRequested();
	void openChatRequested(const ChatKey &chat);
	void chatClosed(const ChatKey &chat);
	void windowResized(const QSize &size);
	void setupPackRequested();

protected:
	void resizeEvent(QResizeEvent *event) override;
	void changeEvent(QEvent *event) override;
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragMoveEvent(QDragMoveEvent *event) override;
	void dragLeaveEvent(QDragLeaveEvent *event) override;
	void dropEvent(QDropEvent *event) override;

private:
	void rebuildTabBar();
	void updateWindowTitle();

	IShellBackend *_backend = nullptr;
	SmileyManager *_smilies = nullptr;
	ChatWindowMode _mode = ChatWindowMode::Tabbed;
	bool _compact = false;
	bool _sendOnEnter = true;
	bool _convertSmiliesToEmojiOnSend = true;
	bool _renderEmojiAsKolobok = true;
	ChatKey _activeChat;

	QipChatTabBar *_tabBar = nullptr;
	QStackedWidget *_stack = nullptr;
	QVector<ChatKey> _chatOrder;
	QHash<ChatKey, ChatPaneWidget*> _panes;
};

} // namespace Gram2k
