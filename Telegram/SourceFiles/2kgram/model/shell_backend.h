#pragma once

#include "2kgram/model/types.h"

#include <QtCore/QObject>
#include <QtCore/QStringList>

namespace Gram2k {

class IShellBackend : public QObject {
	Q_OBJECT

public:
	explicit IShellBackend(QObject *parent = nullptr) : QObject(parent) {}
	~IShellBackend() override = default;

	[[nodiscard]] virtual bool isLiveTelegram() const { return false; }
	[[nodiscard]] virtual PeerKey selfPeerId() const { return 0; }
	[[nodiscard]] virtual QString selfDisplayName() const = 0;
	[[nodiscard]] virtual QString selfUinOrHandle() const = 0;
	[[nodiscard]] virtual OnlineStatus selfStatus() const = 0;
	[[nodiscard]] virtual bool ghostModeActive() const = 0;
	[[nodiscard]] virtual bool soundNotificationsEnabled() const { return true; }

	[[nodiscard]] virtual QVector<ContactItem> contacts() const = 0;
	[[nodiscard]] virtual ContactItem contact(PeerKey peerId) const = 0;
	[[nodiscard]] virtual QVector<TopicItem> topics(PeerKey peerId) const {
		Q_UNUSED(peerId);
		return {};
	}
	[[nodiscard]] virtual QString chatTitle(const ChatKey &chat) const {
		const auto c = contact(chat.peerId);
		if (!chat.isTopic()) {
			return c.displayName;
		}
		for (const auto &t : topics(chat.peerId)) {
			if (t.topicRootId == chat.topicRootId) {
				return QStringLiteral("%1 — #%2").arg(c.displayName, t.title);
			}
		}
		return QStringLiteral("%1 — #%2").arg(c.displayName).arg(chat.topicRootId);
	}

	[[nodiscard]] virtual QVector<MessageItem> messages(const ChatKey &chat) const = 0;
	[[nodiscard]] virtual bool hasMoreOlderMessages(const ChatKey &chat) const {
		Q_UNUSED(chat);
		return false;
	}
	[[nodiscard]] virtual bool isLoadingOlderMessages(const ChatKey &chat) const {
		Q_UNUSED(chat);
		return false;
	}
	[[nodiscard]] virtual QString mediaLocalFilePath(const ChatKey &chat, MessageKey msgId) const {
		Q_UNUSED(chat);
		Q_UNUSED(msgId);
		return {};
	}
	[[nodiscard]] virtual QString suggestedMediaFileName(const ChatKey &chat, MessageKey msgId) const {
		Q_UNUSED(chat);
		Q_UNUSED(msgId);
		return {};
	}

	// ===== Unified Telegram + AyuGram Settings Access =====
	virtual void populateCoreSettings(SettingsSnapshot &out) const { Q_UNUSED(out); }
	virtual void applyCoreSettings(const SettingsSnapshot &s) { Q_UNUSED(s); }

	[[nodiscard]] virtual SelfProfileInfo selfProfile() const { return {}; }
	[[nodiscard]] virtual QVector<ChatFolderItem> chatFolders() const { return {}; }
	[[nodiscard]] virtual QVector<MediaDeviceItem> mediaDevices(int kind) const {
		Q_UNUSED(kind);
		return {};
	}
	[[nodiscard]] virtual QVector<ProxyServerItem> proxyServers() const { return {}; }
	[[nodiscard]] virtual QVector<RegexFilterItem> ayuRegexFilters() const { return {}; }
	[[nodiscard]] virtual QString localCacheSizeText() const { return QStringLiteral("0 МБ"); }

public Q_SLOTS:
	virtual void setSelfStatus(OnlineStatus status) = 0;
	virtual void setSoundNotificationsEnabled(bool enabled) { Q_UNUSED(enabled); }
	virtual void setChatArchived(PeerKey peerId, bool archived) {
		Q_UNUSED(peerId);
		Q_UNUSED(archived);
	}
	virtual void setChatMuted(PeerKey peerId, bool muted) {
		Q_UNUSED(peerId);
		Q_UNUSED(muted);
	}

	virtual void sendMessage(const ChatKey &chat, const QString &text, const ReplyQuote &reply = {}) = 0;
	virtual void sendAttachment(const ChatKey &chat, const QStringList &filePaths, bool asPhoto) {
		Q_UNUSED(chat);
		Q_UNUSED(filePaths);
		Q_UNUSED(asPhoto);
	}
	virtual void sendAttachments(
			const ChatKey &chat,
			const QVector<PendingAttachment> &attachments,
			const QString &caption,
			bool compressMedia,
			const ReplyQuote &reply = {}) {
		Q_UNUSED(caption);
		Q_UNUSED(reply);
		QStringList paths;
		for (const auto &att : attachments) {
			if (!att.filePath.isEmpty()) {
				paths.append(att.filePath);
			}
		}
		if (!paths.isEmpty()) {
			sendAttachment(chat, paths, compressMedia);
		}
	}
	virtual void markChatRead(const ChatKey &chat) = 0;
	virtual void openNativeSettings() = 0;
	virtual void openNativeSettingsSection(const QString &sectionKey) {
		Q_UNUSED(sectionKey);
		openNativeSettings();
	}
	virtual void updateSelfProfile(
		const QString &firstName,
		const QString &lastName,
		const QString &bio,
		const QString &username) {
		Q_UNUSED(firstName);
		Q_UNUSED(lastName);
		Q_UNUSED(bio);
		Q_UNUSED(username);
	}
	virtual void updateSelfAvatar(const QString &filePath) { Q_UNUSED(filePath); }
	virtual void logOutAccount() {}

	virtual void requestPrivacyAndSecurity() {}
	virtual void savePrivacyRules(const PrivacyRulesSnapshot &rules) { Q_UNUSED(rules); }
	virtual void unblockPeer(PeerKey peerId) { Q_UNUSED(peerId); }

	virtual void requestActiveSessions() {}
	virtual void terminateSession(quint64 hash) { Q_UNUSED(hash); }
	virtual void terminateAllOtherSessions() {}
	virtual void setSessionsTtlDays(int days) { Q_UNUSED(days); }

	virtual void saveChatFolder(const ChatFolderItem &folder) { Q_UNUSED(folder); }
	virtual void deleteChatFolder(int folderId) { Q_UNUSED(folderId); }

	virtual void addOrSelectProxy(const ProxyServerItem &item) { Q_UNUSED(item); }
	virtual void removeProxy(int index) { Q_UNUSED(index); }
	virtual void selectProxy(int index) { Q_UNUSED(index); }
	virtual void applyProxyMode(int mode, bool tryIPv6, bool useForCalls) {
		Q_UNUSED(mode);
		Q_UNUSED(tryIPv6);
		Q_UNUSED(useForCalls);
	}
	virtual bool openProxyLink(const QString &urlStr) {
		Q_EMIT proxyLinkRequested(urlStr);
		return true;
	}

	virtual void addAyuRegexFilter(const QString &pattern, bool caseInsensitive, bool reversed) {
		Q_UNUSED(pattern);
		Q_UNUSED(caseInsensitive);
		Q_UNUSED(reversed);
	}
	virtual void toggleAyuRegexFilter(const QString &idHex, bool enabled) {
		Q_UNUSED(idHex);
		Q_UNUSED(enabled);
	}
	virtual void deleteAyuRegexFilter(const QString &idHex) { Q_UNUSED(idHex); }
	virtual void clearAyuRegexFilters() {}

	virtual void clearLocalCache() {}
	virtual void registerUrlScheme() {}
	virtual void resetAyuSettings() {}
	virtual void openMedia(const ChatKey &chat, MessageKey msgId) {
		Q_UNUSED(chat);
		Q_UNUSED(msgId);
	}
	virtual void saveMediaToFile(const ChatKey &chat, MessageKey msgId, const QString &destPath) {
		Q_UNUSED(chat);
		Q_UNUSED(msgId);
		Q_UNUSED(destPath);
	}
	virtual void showMediaInFolder(const ChatKey &chat, MessageKey msgId) {
		Q_UNUSED(chat);
		Q_UNUSED(msgId);
	}
	virtual void toggleVoicePlayback(const ChatKey &chat, MessageKey msgId) {
		Q_UNUSED(chat);
		Q_UNUSED(msgId);
	}
	virtual void loadOlderMessages(const ChatKey &chat) { Q_UNUSED(chat); }
	virtual void loadMessagesAround(const ChatKey &chat, MessageKey targetMsgId) {
		Q_UNUSED(chat);
		Q_UNUSED(targetMsgId);
	}
	// Independent history & per-chat server search APIs (used by MessageHistoryDialog
	// so browsing/searching history never interferes with live ChatPaneWidget state).
	virtual int requestHistorySlice(PeerKey peerId, MessageKey offsetMsgId = 0, int limit = 50) {
		Q_UNUSED(peerId);
		Q_UNUSED(offsetMsgId);
		Q_UNUSED(limit);
		return 0;
	}
	virtual int requestHistoryAround(PeerKey peerId, MessageKey targetMsgId, int limit = 40) {
		Q_UNUSED(peerId);
		Q_UNUSED(targetMsgId);
		Q_UNUSED(limit);
		return 0;
	}
	virtual int requestPeerSearch(PeerKey peerId, const QString &query, MessageKey offsetMsgId = 0, int limit = 50) {
		Q_UNUSED(peerId);
		Q_UNUSED(query);
		Q_UNUSED(offsetMsgId);
		Q_UNUSED(limit);
		return 0;
	}

	virtual void requestTopics(PeerKey peerId) { Q_UNUSED(peerId); }
	virtual void requestFullPeerInfo(PeerKey peerId) { Q_UNUSED(peerId); }
	virtual void requestSharedMedia(PeerKey peerId, SharedMediaCategory category) {
		Q_UNUSED(peerId);
		Q_UNUSED(category);
	}
	virtual void requestGroupMembers(PeerKey peerId) { Q_UNUSED(peerId); }
	virtual void requestPeerGifts(PeerKey peerId) { Q_UNUSED(peerId); }
	virtual void searchGlobalPeers(const QString &query) { Q_UNUSED(query); }

Q_SIGNALS:
	void selfStatusChanged(OnlineStatus status, bool ghostMode);
	void soundNotificationsChanged(bool enabled);
	void contactsChanged();
	void contactUpdated(PeerKey peerId);
	void topicsChanged(PeerKey peerId);
	void messageAdded(const ChatKey &chat, const MessageItem &message);
	void messageUpdated(const ChatKey &chat, const MessageItem &message);
	void messageThumbnailReady(PeerKey peerId, MessageKey msgId, const QImage &thumbnail);
	void historySliceLoaded(int requestId, PeerKey peerId, const QVector<MessageItem> &messages, bool hasMore);
	void historyAroundLoaded(int requestId, PeerKey peerId, MessageKey targetMsgId, const QVector<MessageItem> &messages, bool hasOlder, bool hasNewer);
	void peerSearchResultsReady(int requestId, PeerKey peerId, const QString &query, int totalCount, const QVector<MessageItem> &matches, bool hasMore);
	void voicePlaybackStateChanged(PeerKey peerId, MessageKey msgId, bool playing, const QString &progressText);
	void incomingPopupRequested(const ChatKey &chat, const QString &senderName, const QString &text);
	void outgoingMessageSent(PeerKey peerId);
	void contactCameOnline(PeerKey peerId);
	void sessionConnected();
	void sharedMediaLoaded(PeerKey peerId, SharedMediaCategory category, const QVector<MessageItem> &items);
	void groupMembersLoaded(PeerKey peerId, const QVector<PeerMemberItem> &members);
	void peerGiftsLoaded(PeerKey peerId, const QVector<GiftItem> &gifts);
	void globalSearchResults(const QString &query, const QVector<ContactItem> &results);
	void settingsFeedback(bool ok, const QString &message);
	void privacyAndSecurityLoaded(const PrivacyRulesSnapshot &rules);
	void blockedPeersLoaded(const QVector<BlockedUserItem> &peers);
	void activeSessionsLoaded(const QVector<ActiveSessionItem> &sessions, int ttlDays);
	void chatFoldersChanged();
	void proxyServersChanged();
	void proxyLinkRequested(const QString &urlStr);
	void ayuRegexFiltersChanged();
	void localCacheSizeChanged(const QString &sizeText);
};

} // namespace Gram2k
