#pragma once

#include "nostalgy/model/types.h"

#include <QtCore/QObject>
#include <QtCore/QStringList>

namespace Nostalgy {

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
	virtual void markChatRead(const ChatKey &chat) = 0;
	virtual void openNativeSettings() = 0;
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
	void voicePlaybackStateChanged(PeerKey peerId, MessageKey msgId, bool playing, const QString &progressText);
	void incomingPopupRequested(const ChatKey &chat, const QString &senderName, const QString &text);
	void outgoingMessageSent(PeerKey peerId);
	void contactCameOnline(PeerKey peerId);
	void sessionConnected();
	void sharedMediaLoaded(PeerKey peerId, SharedMediaCategory category, const QVector<MessageItem> &items);
	void groupMembersLoaded(PeerKey peerId, const QVector<PeerMemberItem> &members);
	void peerGiftsLoaded(PeerKey peerId, const QVector<GiftItem> &gifts);
	void globalSearchResults(const QString &query, const QVector<ContactItem> &results);
};

} // namespace Nostalgy
