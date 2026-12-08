#pragma once

#include "2kgram/model/shell_backend.h"

#include "base/timer.h"
#include "rpl/lifetime.h"
#include "ui/userpic_view.h"

#include <QtCore/QHash>
#include <QtCore/QSet>
#include <functional>
#include <memory>

class History;
class HistoryItem;
class PeerData;

namespace Data {
class DocumentMedia;
class PhotoMedia;
} // namespace Data

namespace Media::Audio {
class Track;
} // namespace Media::Audio

namespace Main {
class Session;
} // namespace Main

namespace Gram2k {

class AyuGramBackend final : public IShellBackend {
	Q_OBJECT

public:
	explicit AyuGramBackend(QObject *parent = nullptr);
	~AyuGramBackend() override;

	void setSession(Main::Session *session);
	[[nodiscard]] Main::Session *session() const { return _session; }

	void setNativeSettingsHandler(std::function<void()> handler);
	void setNativeSettingsSectionHandler(std::function<void(const QString &)> handler);
	void playLocalSoundFile(const QString &filePath);

	bool isLiveTelegram() const override { return true; }
	PeerKey selfPeerId() const override;
	QString selfDisplayName() const override;
	QString selfUinOrHandle() const override;
	OnlineStatus selfStatus() const override;
	bool ghostModeActive() const override;
	bool soundNotificationsEnabled() const override;

	QVector<ContactItem> contacts() const override;
	ContactItem contact(PeerKey peerId) const override;
	QVector<TopicItem> topics(PeerKey peerId) const override;
	QVector<MessageItem> messages(const ChatKey &chat) const override;
	bool hasMoreOlderMessages(const ChatKey &chat) const override;
	bool isLoadingOlderMessages(const ChatKey &chat) const override;
	QString mediaLocalFilePath(const ChatKey &chat, MessageKey msgId) const override;
	QString suggestedMediaFileName(const ChatKey &chat, MessageKey msgId) const override;

	void populateCoreSettings(SettingsSnapshot &out) const override;
	void applyCoreSettings(const SettingsSnapshot &s) override;

	SelfProfileInfo selfProfile() const override;
	QVector<ChatFolderItem> chatFolders() const override;
	QVector<MediaDeviceItem> mediaDevices(int kind) const override;
	QVector<ProxyServerItem> proxyServers() const override;
	QVector<RegexFilterItem> ayuRegexFilters() const override;
	QString localCacheSizeText() const override;

public Q_SLOTS:
	void setSelfStatus(OnlineStatus status) override;
	void setSoundNotificationsEnabled(bool enabled) override;
	void setChatArchived(PeerKey peerId, bool archived) override;
	void setChatMuted(PeerKey peerId, bool muted) override;
	void sendMessage(const ChatKey &chat, const QString &text, const ReplyQuote &reply = {}) override;
	void sendAttachment(const ChatKey &chat, const QStringList &filePaths, bool asPhoto) override;
	void sendAttachments(
		const ChatKey &chat,
		const QVector<PendingAttachment> &attachments,
		const QString &caption,
		bool compressMedia,
		const ReplyQuote &reply = {}) override;
	void markChatRead(const ChatKey &chat) override;
	void openNativeSettings() override;
	void openNativeSettingsSection(const QString &sectionKey) override;
	void updateSelfProfile(
		const QString &firstName,
		const QString &lastName,
		const QString &bio,
		const QString &username) override;
	void updateSelfAvatar(const QString &filePath) override;
	void logOutAccount() override;

	void requestPrivacyAndSecurity() override;
	void savePrivacyRules(const PrivacyRulesSnapshot &rules) override;
	void unblockPeer(PeerKey peerId) override;

	void requestActiveSessions() override;
	void terminateSession(quint64 hash) override;
	void terminateAllOtherSessions() override;
	void setSessionsTtlDays(int days) override;

	void saveChatFolder(const ChatFolderItem &folder) override;
	void deleteChatFolder(int folderId) override;

	void addOrSelectProxy(const ProxyServerItem &item) override;
	void removeProxy(int index) override;
	void selectProxy(int index) override;
	void applyProxyMode(int mode, bool tryIPv6, bool useForCalls) override;

	void addAyuRegexFilter(const QString &pattern, bool caseInsensitive, bool reversed) override;
	void toggleAyuRegexFilter(const QString &idHex, bool enabled) override;
	void deleteAyuRegexFilter(const QString &idHex) override;
	void clearAyuRegexFilters() override;

	void clearLocalCache() override;
	void registerUrlScheme() override;
	void resetAyuSettings() override;
	void openMedia(const ChatKey &chat, MessageKey msgId) override;
	void toggleVoicePlayback(const ChatKey &chat, MessageKey msgId) override;
	void saveMediaToFile(const ChatKey &chat, MessageKey msgId, const QString &destPath) override;
	void showMediaInFolder(const ChatKey &chat, MessageKey msgId) override;
	void loadOlderMessages(const ChatKey &chat) override;
	void loadMessagesAround(const ChatKey &chat, MessageKey targetMsgId) override;
	int requestHistorySlice(PeerKey peerId, MessageKey offsetMsgId = 0, int limit = 50) override;
	int requestHistoryAround(PeerKey peerId, MessageKey targetMsgId, int limit = 40) override;
	int requestPeerSearch(PeerKey peerId, const QString &query, MessageKey offsetMsgId = 0, int limit = 50) override;
	void requestTopics(PeerKey peerId) override;
	void requestFullPeerInfo(PeerKey peerId) override;
	void requestSharedMedia(PeerKey peerId, SharedMediaCategory category) override;
	void requestGroupMembers(PeerKey peerId) override;
	void requestPeerGifts(PeerKey peerId) override;
	void searchGlobalPeers(const QString &query) override;

private:
	void scheduleContactsRefresh();
	void scheduleContactUpdate(PeerKey peerId);
	void flushPendingContactUpdates();
	void scheduleChatRefresh(const ChatKey &chat);
	void flushPendingChatRefreshes();
	void ensureHistoryLoaded(const ChatKey &chat) const;
	void loadTopicSlice(const ChatKey &chat, MessageKey offsetId, int limit, bool isOlder) const;
	[[nodiscard]] ContactItem buildContactItem(not_null<History*> history, bool forceArchived = false, bool withAvatar = false) const;
	[[nodiscard]] ContactItem buildPeerContactItem(not_null<PeerData*> peer, bool withAvatar = false) const;
	[[nodiscard]] MessageItem buildMessageItem(not_null<HistoryItem*> item) const;
	[[nodiscard]] QImage resolveThumbnail(not_null<HistoryItem*> item, const QSize &targetSize) const;
	[[nodiscard]] QImage resolveDocumentThumbnail(DocumentData *doc, FullMsgId origin, const QSize &targetSize) const;
	[[nodiscard]] QImage resolveAvatar(not_null<PeerData*> peer) const;

	Main::Session *_session = nullptr;
	OnlineStatus _localStatus = OnlineStatus::Online;
	bool _soundEnabled = true;
	std::function<void()> _nativeSettingsHandler;
	std::function<void(const QString &)> _nativeSettingsSectionHandler;
	mutable QString _cachedStorageSizeText = QStringLiteral("Подсчёт...");
	rpl::lifetime _settingsLifetime;
	std::unique_ptr<Media::Audio::Track> _sfxTrack;
	mutable QHash<PeerKey, bool> _peerOnlineCache;

	mutable QSet<ChatKey> _historyRequested;
	mutable QSet<ChatKey> _loadingOlderChats;
	mutable QSet<ChatKey> _reachedStartChats;
	mutable QHash<ChatKey, QVector<MessageKey>> _topicMsgIds;
	mutable QHash<ChatKey, QVector<MessageKey>> _extraLoadedMsgIds;
	mutable QSet<PeerKey> _forumSubscribed;

	struct PendingPhotoSave {
		uint64_t photoId = 0;
		PeerKey peerId = 0;
		MessageKey msgId = 0;
		QString destPath;
	};
	mutable QVector<PendingPhotoSave> _pendingPhotoSaves;
	mutable QHash<QPair<PeerKey, MessageKey>, QString> _savedMediaPaths;

	struct CachedThumb {
		uint64_t mediaId = 0;
		QImage image;
	};
	struct WaitingThumbnail {
		PeerKey peerId = 0;
		MessageKey msgId = 0;
		QSize targetSize;
		uint64_t mediaId = 0;
		bool isPhoto = false;
		bool wantGood = false;
	};
	mutable QHash<uint64_t, std::shared_ptr<Data::PhotoMedia>> _photoViews;
	mutable QHash<uint64_t, std::shared_ptr<Data::DocumentMedia>> _docViews;
	mutable QHash<PeerKey, Ui::PeerUserpicView> _userpics;
	mutable QHash<QPair<PeerKey, MessageKey>, CachedThumb> _thumbCache;
	mutable QHash<QPair<PeerKey, MessageKey>, WaitingThumbnail> _waitingThumbnails;
	mutable QHash<uint64_t, QVector<QPair<ChatKey, MessageKey>>> _webPageRefs;
	mutable QSet<PeerKey> _peersWaitingAvatars;
	int _nextHistoryRequestId = 1;

	QSet<PeerKey> _pendingContactUpdates;
	QSet<ChatKey> _pendingChatRefreshes;
	base::Timer _contactsDebounce;
	base::Timer _contactUpdateDebounce;
	base::Timer _chatRefreshDebounce;

	// Active voice playback state
	PeerKey _playingVoicePeer = 0;
	MessageKey _playingVoiceMsg = 0;
	bool _playingVoiceActive = false;
	QString _playingVoiceProgress;
	crl::time _lastVoiceUiUpdate = 0;

	rpl::lifetime _sessionLifetime;
};

} // namespace Gram2k
