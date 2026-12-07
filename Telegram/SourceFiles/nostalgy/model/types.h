#pragma once

#include <QtCore/QDateTime>
#include <QtCore/QHashFunctions>
#include <QtCore/QSize>
#include <QtCore/QString>
#include <QtCore/QVector>
#include <QtGui/QColor>
#include <QtGui/QImage>
#include <cstdint>

namespace Nostalgy {

using PeerKey = std::uint64_t;
using MessageKey = std::int64_t;

// Identifies either a normal peer chat (topicRootId == 0) or a specific Forum topic thread (topicRootId > 0).
struct ChatKey {
	PeerKey peerId = 0;
	MessageKey topicRootId = 0;

	[[nodiscard]] bool isValid() const { return peerId != 0; }
	[[nodiscard]] bool isTopic() const { return topicRootId != 0; }
	bool operator==(const ChatKey &other) const = default;
};

inline size_t qHash(const ChatKey &k, size_t seed = 0) noexcept {
	return ::qHashMulti(seed, k.peerId, k.topicRootId);
}

enum class OnlineStatus {
	FreeForChat,
	Online,
	Away,
	NotAvailable,
	Occupied,
	DoNotDisturb,
	Invisible,        // AyuGram Ghost Mode
	InvisibleForAll,  // Strict AyuGram Ghost Mode
	Offline,
};

enum class ContactKind {
	User,
	Group,
	Channel,
	Bot,
};

enum class ChatWindowMode {
	Separate,
	Tabbed,
};

enum class SharedMediaCategory {
	Photos,
	Videos,
	Files,
	VoiceAndAudio,
	Links,
	Gifs,
};

struct ContactItem {
	PeerKey peerId = 0;
	QString displayName;
	QString username;
	QString groupName;
	ContactKind kind = ContactKind::User;
	OnlineStatus status = OnlineStatus::Offline;
	QString statusText;
	int unreadCount = 0;
	bool hasIncomingFlash = false;
	bool isTyping = false;
	QString typingText;
	QString lastMessagePreview;
	// Modern Telegram peer metadata
	bool isSelf = false;
	bool isArchived = false;
	bool isForum = false;
	bool isMuted = false;
	bool isReadOnlyChannel = false;
	QString phone;
	QString birthdayText;
	QString about;
	int membersCount = 0;
	int onlineCount = 0;
	int commonChatsCount = 0;
	QImage avatar;
};

struct TopicItem {
	PeerKey peerId = 0;
	MessageKey topicRootId = 0;
	QString title;
	int unreadCount = 0;
	bool isPinned = false;
	bool isClosed = false;
	bool isGeneral = false;
	QColor iconColor;
};

struct PeerMemberItem {
	PeerKey peerId = 0;
	QString displayName;
	QString username;
	QString roleLabel; // e.g. "Владелец", "Админ"
	OnlineStatus status = OnlineStatus::Offline;
	QString statusText;
	QImage avatar;
};

struct GiftItem {
	std::uint64_t id = 0;
	QString title;
	QString senderName;
	QString messageText;
	QDateTime date;
	std::int64_t stars = 0;
	bool isUnique = false;
	int uniqueNumber = 0;
	QImage thumbnail;
};

enum class AttachmentKind {
	None,
	Photo,
	Video,
	File,
	Voice,
	Sticker,
};

struct ReactionBadge {
	QString emoji;
	int count = 0;
	bool chosen = false;
};

struct ReplyQuote {
	MessageKey replyToMsgId = 0;
	QString senderName;
	QString quoteText;
	int quoteOffset = 0;

	[[nodiscard]] bool isValid() const { return replyToMsgId != 0; }
};

struct MessageItem {
	MessageKey id = 0;
	PeerKey peerId = 0;
	MessageKey topicRootId = 0;
	QString senderName;
	QString text;
	QDateTime timestamp;
	bool outgoing = false;
	bool isDeleted = false; // AyuGram Anti-Recall
	bool isEdited = false;  // AyuGram Edit History
	bool isRead = true;
	// Rich Telegram extensions rendered in classic QIP style
	QString replySender;
	QString replyPreview;
	bool isQuote = false;
	AttachmentKind attachmentKind = AttachmentKind::None;
	QString attachmentTitle;
	QString attachmentMeta;
	QImage thumbnail;
	QSize thumbnailSize;
	bool isVoicePlaying = false;
	QString voiceProgressText;
	QVector<ReactionBadge> reactions;
};

struct SettingsSnapshot {
	// General
	bool autostart = false;
	bool showTrayIcon = true;
	bool hideNativeHost = true;
	bool disableAds = true;
	bool disableStories = false;
	bool disableOpenLinkWarning = false;

	// Contact List
	bool showOfflineContacts = true;
	bool showGroups = true;
	bool showOnlineCounters = true;
	bool sortByRecent = false;

	// Messaging
	ChatWindowMode defaultChatMode = ChatWindowMode::Tabbed;
	bool compactMode = false;
	bool sendOnEnter = true;
	bool showSeconds = true;
	bool simpleQuotes = true;
	bool convertSmiliesToEmojiOnSend = true;
	bool renderEmojiAsKoloboks = true;

	// Saved global window sizes
	QSize contactListSize = QSize(274, 560);
	QSize chatWindowSize = QSize(560, 440);

	// Events & Sounds
	bool showPopups = true;
	int popupDurationSec = 5;
	bool playSounds = true;
	bool soundIncoming = true;
	bool soundUseUhOh = true; // true = ICQ sndUhOh.wav (по умолчанию), false = QIP 2010 sndIncMsg.wav
	bool soundOutgoing = true;
	bool soundOnline = false; // Выключен по умолчанию (контакт в сети)
	bool soundStartup = true;
	bool disableNotificationsDelay = true;
	bool flashUnread = true;

	// Packs & Updates
	bool packSetupPrompted = false;
	bool autoCheckUpdates = true;
	qint64 lastUpdateCheckEpoch = 0;
	QString skippedUpdateVersion;
	QString updateFeedUrl;

	// AyuGram Ghost Mode (mirrors GhostModeAccountSettings)
	bool ghostModeActive = false;
	bool sendReadMessages = true;
	bool sendReadStories = true;
	bool sendOnlinePackets = true;
	bool sendUploadProgress = true;
	bool sendOfflineAfterOnline = false;
	bool markReadAfterAction = true;
	bool useScheduledMessages = false;
	bool sendWithoutSoundInGhost = true;

	// AyuGram History & Spy (mirrors AyuSettings)
	bool saveDeletedMessages = true;
	bool saveMessagesHistory = true;
	bool saveForBots = false;
	bool semiTransparentDeleted = true;
	QString deletedMark = QStringLiteral("[deleted]");
	QString editedMark = QStringLiteral("[edited]");
	bool filtersEnabled = true;
	bool hideFromBlocked = false;
	bool streamerMode = false;
	bool showGhostToggleInTray = true;

	// Connection / Proxy
	int proxyType = 0; // 0=None, 1=SOCKS5, 2=HTTP, 3=MTProto
	QString proxyHost;
	int proxyPort = 1080;
	QString proxyUser;

	// Appearance
	QString skinPath;
	int contactFontSize = 8;
	bool forceLightTitleBar = true;
	bool showReactions = true;
};

} // namespace Nostalgy
