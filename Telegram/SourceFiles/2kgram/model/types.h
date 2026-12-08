#pragma once

#include <QtCore/QDateTime>
#include <QtCore/QHashFunctions>
#include <QtCore/QSize>
#include <QtCore/QString>
#include <QtCore/QVector>
#include <QtGui/QColor>
#include <QtGui/QImage>
#include <cstdint>

namespace Gram2k {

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

struct PendingAttachment {
	QString filePath;       // Non-empty for local files on disk
	QImage pastedImage;     // Non-null for in-memory clipboard images (screenshots, copied images)
	QByteArray pastedBytes; // Optional original encoded bytes from clipboard
	QString displayName;
	qint64 fileSize = 0;
	bool isImage = false;
	QImage thumbnail;       // Pre-scaled small preview for the staging chip
};

enum class TextEntityKind {
	Bold,
	Italic,
	Underline,
	StrikeOut,
	Code,       // inline `code` (click to copy)
	Pre,        // fenced ```lang\ncode\n``` (click to copy + optional language)
	Blockquote, // quoted block
	Spoiler,    // ||spoiler||
	Url,        // auto-detected URL
	CustomUrl,  // [label](url), data = url
};

struct MessageEntity {
	TextEntityKind kind = TextEntityKind::Code;
	int offset = 0; // UTF-16 offset into MessageItem::text
	int length = 0; // UTF-16 length
	QString data;   // language for Pre, URL for CustomUrl
};

struct MessageItem {
	MessageKey id = 0;
	PeerKey peerId = 0;
	MessageKey topicRootId = 0;
	QString senderName;
	QString text;
	QVector<MessageEntity> entities;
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

enum class PrivacyLevel {
	Everyone = 0,
	Contacts = 1,
	Nobody = 2,
};

struct SelfProfileInfo {
	QString firstName;
	QString lastName;
	QString username;
	QString bio;
	QString phone;
};

struct PrivacyRulesSnapshot {
	PrivacyLevel phoneNumber = PrivacyLevel::Contacts;
	PrivacyLevel lastSeen = PrivacyLevel::Everyone;
	PrivacyLevel profilePhoto = PrivacyLevel::Everyone;
	PrivacyLevel forwards = PrivacyLevel::Everyone;
	PrivacyLevel calls = PrivacyLevel::Everyone;
	PrivacyLevel callsP2P = PrivacyLevel::Contacts;
	PrivacyLevel invites = PrivacyLevel::Everyone;
	PrivacyLevel voices = PrivacyLevel::Everyone;
	PrivacyLevel about = PrivacyLevel::Everyone;
	PrivacyLevel birthday = PrivacyLevel::Contacts;

	bool archiveAndMuteNew = false;
	bool hideReadTime = false;
	bool disableSensitiveContent = false;
	int defaultHistoryTtlSec = 0; // 0, 86400, 604800, 2592000
	int accountTtlDays = 180;     // 30, 90, 180, 365
	bool hasLocalPasscode = false;
	bool hasCloudPassword = false;
};

struct BlockedUserItem {
	PeerKey peerId = 0;
	QString displayName;
	QString username;
};

struct ActiveSessionItem {
	quint64 hash = 0;
	QString deviceModel;
	QString appName;
	QString platform;
	QString ip;
	QString location;
	QString activeTime;
	bool isCurrent = false;
};

struct ChatFolderItem {
	int id = 0;
	QString title;
	bool includeContacts = true;
	bool includeNonContacts = false;
	bool includeGroups = false;
	bool includeChannels = false;
	bool includeBots = false;
	bool excludeMuted = false;
	bool excludeRead = false;
	bool excludeArchived = true;
};

struct MediaDeviceItem {
	QString id;
	QString name;
};

struct ProxyServerItem {
	int type = 0; // 0=SOCKS5, 1=HTTP, 2=MTProto
	QString host;
	int port = 1080;
	QString user;
	QString passwordOrSecret;
	bool selected = false;
};

struct RegexFilterItem {
	QString idHex;
	QString pattern;
	bool enabled = true;
	bool reversed = false;
	bool caseInsensitive = true;
	qint64 dialogId = 0;
};

struct SettingsSnapshot {
	// ===== 2kGram Preferences (saved in 2kgram.ini) =====
	// Window & QIP Interface
	ChatWindowMode defaultChatMode = ChatWindowMode::Tabbed;
	bool compactMode = false;
	bool sendOnEnter = true;
	bool hideNativeHost = true;
	bool showOfflineContacts = true;
	bool showGroups = true;
	bool showOnlineCounters = true;
	bool sortByRecent = false;
	bool showPopups = true;
	int popupDurationSec = 5;
	bool flashUnread = true;
	QString skinPath;
	int contactFontSize = 8;
	bool forceLightTitleBar = true;
	bool showReactions = true;
	QSize contactListSize = QSize(274, 560);
	QSize chatWindowSize = QSize(560, 440);

	// Kolobok Smilies & QIP 2010 Sounds
	bool packSetupPrompted = false;
	bool convertSmiliesToEmojiOnSend = true;
	bool renderEmojiAsKoloboks = true;
	bool playSounds = true;
	bool soundIncoming = true;
	bool soundUseUhOh = true; // true = ICQ sndUhOh.wav, false = QIP 2010 sndIncMsg.wav
	bool soundMuteInActiveChat = true;
	bool soundOutgoing = true;
	bool soundOnline = false;
	bool soundStartup = true;

	// 2kGram Updates
	bool autoCheckUpdates = true;
	qint64 lastUpdateCheckEpoch = 0;
	QString skippedUpdateVersion;
	QString updateFeedUrl;

	// ===== Telegram Core Settings =====
	// System & Startup
	bool autostart = false;
	bool showTrayIcon = true;
	int tgWorkMode = 0; // 0=WindowAndTray, 1=TrayOnly, 2=WindowOnly
	bool tgHardwareAcceleratedVideo = true;
	bool tgPowerSavingEnabled = false;
	QString tgLanguageName = QStringLiteral("Русский");

	// Telegram Notifications
	bool tgDesktopNotify = false;
	bool tgSoundNotify = false;
	bool tgFlashBounceNotify = true;
	int tgNotifyView = 0; // 0=ShowPreview, 1=ShowName, 2=ShowNothing
	bool tgIncludeMutedCounter = false;
	bool tgIncludeMutedCounterFolders = true;
	bool tgCountUnreadMessages = true;
	bool tgNotifyAboutPinned = true;
	bool tgNotifyPrivate = true;
	bool tgNotifyGroups = true;
	bool tgNotifyChannels = false;

	// Telegram Chats, Media & Storage
	bool tgLargeEmoji = true;
	bool tgReplaceEmoji = true;
	bool tgSpellchecker = true;
	bool tgAutoDownloadDictionaries = true;
	bool tgAskDownloadPath = false;
	QString tgDownloadPath;
	bool tgAutoDownloadPhotoPrivate = true;
	bool tgAutoDownloadPhotoGroups = true;
	bool tgAutoDownloadPhotoChannels = true;
	bool tgAutoDownloadFilePrivate = false;
	bool tgAutoDownloadFileGroups = false;
	bool tgAutoDownloadFileChannels = false;
	bool tgAutoPlayGif = true;
	bool tgAutoPlayVideo = true;
	QString tgCacheSizeText;

	// Telegram Calls & Audio
	QString tgPlaybackDeviceId;
	QString tgCaptureDeviceId;
	QString tgCameraDeviceId;
	int tgCallOutputVolume = 100;
	int tgCallInputVolume = 100;
	bool tgCallAudioDucking = true;

	// Telegram Connection & Proxy
	int tgProxyMode = 1; // 0=Disabled, 1=System, 2=Enabled
	bool tgTryIPv6 = false;
	bool tgUseProxyForCalls = false;
	int proxyType = 0; // Quick proxy editor: 0=SOCKS5, 1=HTTP, 2=MTProto
	QString proxyHost;
	int proxyPort = 1080;
	QString proxyUser;
	QString proxyPassword;

	// ===== AyuGram Preferences (2-way synced with AyuSettings) =====
	// Ghost Mode
	bool useGlobalGhostMode = false;
	bool ghostModeActive = false;
	bool sendReadMessages = true;
	bool sendReadStories = true;
	bool sendOnlinePackets = true;
	bool sendUploadProgress = true;
	bool sendOfflineAfterOnline = false;
	bool markReadAfterAction = true;
	bool useScheduledMessages = false;
	int sendWithoutSoundMode = 1; // 0=Never, 1=InGhostMode, 2=Always
	bool suggestGhostBeforeStory = true;

	// Spy & Anti-Recall
	bool saveDeletedMessages = true;
	bool saveMessagesHistory = true;
	bool saveForBots = false;
	bool localPremium = false;
	bool disableAds = true;

	// AyuGram General & WebView
	int translationProvider = 0; // 0=Telegram, 1=Google, 2=Yandex, 3=Native
	int showPeerIdMode = 1;      // 0=Hidden, 1=TelegramApi, 2=BotApi
	bool disableStories = false;
	bool disableOpenLinkWarning = false;
	bool collapseSimilarChannels = false;
	bool hideSimilarChannels = false;
	bool disableNotificationsDelay = true;
	bool filterZalgo = true;
	bool improveLinkPreviews = false;
	bool showSeconds = true;
	bool stickerConfirmation = false;
	bool gifConfirmation = false;
	bool voiceConfirmation = false;
	bool roundConfirmation = false;
	bool spoofWebviewAsAndroid = false;
	bool increaseWebviewHeight = false;
	bool increaseWebviewWidth = false;

	// AyuGram Chats & Messages
	bool showOnlyAddedEmojis = false;
	bool unlimitedRecentStickers = false;
	bool showChannelReactions = true;
	bool showGroupReactions = true;
	bool showPrivateReactions = true;
	int channelBottomButton = 1; // 0=Hidden, 1=MuteUnmute, 2=Discuss
	bool quickAdminShortcuts = false;
	bool disableGreetingSticker = false;
	bool showMessageShot = true;
	bool replaceBottomInfoWithIcons = false;
	QString deletedMark = QStringLiteral("[deleted]");
	QString editedMark = QStringLiteral("[edited]");
	bool removeMessageTail = false;
	bool hideFastShare = false;
	bool simpleQuotes = true;
	bool semiTransparentDeleted = true;
	int messageBubbleRadius = 16;
	double wideMultiplier = 1.0;

	// AyuGram Appearance & Context Menu
	bool hideNotificationBadge = false;
	bool hideNotificationCounters = false;
	bool hideAllChatsFolder = false;
	int avatarCorners = 16;
	bool singleCornerRadius = false;
	bool materialSwitches = true;
	bool disableCustomBackgrounds = false;
	bool hidePremiumStatuses = false;
	QString monoFont;
	bool showGhostToggleInTray = true;
	bool showStreamerToggleInTray = false;
	bool streamerMode = false;
	int ctxReactions = 1;       // 0=Hidden, 1=Visible, 2=VisibleWithModifier
	int ctxViews = 1;
	int ctxHideMessage = 1;
	int ctxUserMessages = 1;
	int ctxMessageDetails = 1;
	int ctxRepeatMessage = 0;
	int ctxAddFilter = 1;

	// AyuGram Filters & Other
	bool filtersEnabled = true;
	bool filtersEnabledInChats = true;
	bool hideFromBlocked = false;
	bool crashReporting = false;
};

} // namespace Gram2k
