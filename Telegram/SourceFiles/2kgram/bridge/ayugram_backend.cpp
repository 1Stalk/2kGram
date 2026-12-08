#include "2kgram/bridge/ayugram_backend.h"
#include "2kgram/ui/message_renderer.h"

#include "api/api_common.h"
#include "api/api_premium.h"
#include "apiwrap.h"
#include "ayu/ayu_settings.h"
#include "ayu/data/messages_storage.h"
#include "base/unixtime.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "core/file_utilities.h"
#include "data/data_audio_msg_id.h"
#include "data/data_birthday.h"
#include "data/data_changes.h"
#include "data/data_channel.h"
#include "data/data_chat.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_document_resolver.h"
#include "data/data_folder.h"
#include "data/data_forum.h"
#include "data/data_forum_topic.h"
#include "data/data_histories.h"
#include "data/data_media_types.h"
#include "data/data_peer.h"
#include "data/data_photo.h"
#include "data/data_photo_media.h"
#include "data/data_replies_list.h"
#include "data/data_session.h"
#include "data/data_star_gift.h"
#include "data/data_user.h"
#include "data/data_web_page.h"
#include "data/notify/data_notify_settings.h"
#include "dialogs/dialogs_indexed_list.h"
#include "dialogs/dialogs_key.h"
#include "dialogs/dialogs_main_list.h"
#include "dialogs/dialogs_row.h"
#include "history/history.h"
#include "history/history_item.h"
#include "history/history_item_components.h"
#include "history/view/history_view_element.h"
#include "main/main_session.h"
#include "media/audio/media_audio.h"
#include "media/audio/media_audio_track.h"
#include "media/player/media_player_instance.h"
#include "media/view/media_view_open_common.h"
#include "storage/localimageloader.h"
#include "storage/storage_media_prepare.h"
#include "ui/chat/attach/attach_prepare.h"
#include "ui/chat/attach/attach_send_files_way.h"
#include "ui/empty_userpic.h"
#include "ui/image/image.h"
#include "ui/painter.h"
#include "ui/text/text_entity.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QMap>
#include <QtCore/QRegularExpression>
#include <QtGui/QLinearGradient>
#include <QtGui/QPainterPath>
#include <algorithm>

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

namespace Gram2k {
namespace {

constexpr auto kContactsRefreshDebounceMs = crl::time(150);
constexpr auto kContactUpdateDebounceMs = crl::time(150);
constexpr auto kChatRefreshDebounceMs = crl::time(120);
constexpr auto kVoiceProgressThrottleMs = crl::time(450);
constexpr int kMaxContactsLoaded = 300;
constexpr int kMaxArchivedLoaded = 150;
constexpr int kInitialHistorySlice = 40;
constexpr int kOlderHistorySlice = 50;
constexpr int kMaxMediaViewsCached = 256;
constexpr int kMaxUserpicsCached = 256;

QString formatDurationSec(int64 seconds) {
	if (seconds < 0) seconds = 0;
	const auto mins = seconds / 60;
	const auto secs = seconds % 60;
	return QStringLiteral("%1:%2")
		.arg(mins)
		.arg(secs, 2, 10, QLatin1Char('0'));
}

QString formatFileSize(int64 bytes) {
	if (bytes <= 0) return QString();
	if (bytes < 1024) {
		return QStringLiteral("%1 B").arg(bytes);
	}
	if (bytes < 1024 * 1024) {
		return QStringLiteral("%1 KB").arg(bytes / 1024);
	}
	return QStringLiteral("%1 MB").arg(QString::number(double(bytes) / (1024.0 * 1024.0), 'f', 1));
}

QSize computePreviewDisplaySize(QSize original, int maxW, int maxH, QSize fallback) {
	QSize s = (original.width() > 0 && original.height() > 0) ? original : fallback;
	const double scale = std::min(
		double(maxW) / double(s.width()),
		double(maxH) / double(s.height()));
	int w = qRound(s.width() * scale);
	int h = qRound(s.height() * scale);
	w = std::clamp(w, 48, maxW);
	h = std::clamp(h, 48, maxH);
	return QSize(w, h);
}

QImage fitThumbnailExact(const QImage &src, const QSize &targetSize) {
	if (src.isNull() || !targetSize.isValid()) return QImage();
	if (src.size() == targetSize) return src;
	const QImage expanded = src.scaled(
		targetSize,
		Qt::KeepAspectRatioByExpanding,
		Qt::SmoothTransformation);
	const int x = qMax(0, (expanded.width() - targetSize.width()) / 2);
	const int y = qMax(0, (expanded.height() - targetSize.height()) / 2);
	return expanded.copy(x, y, targetSize.width(), targetSize.height());
}

QColor topicColorFromId(int32 colorId) {
	if (colorId > 0 && colorId <= 0xFFFFFF) {
		return QColor((colorId >> 16) & 0xFF, (colorId >> 8) & 0xFF, colorId & 0xFF);
	}
	return QColor(0x35, 0x7E, 0xC9);
}

QString formatBirthday(Data::Birthday b) {
	if (!b.day() || !b.month()) {
		return QString();
	}
	if (b.year() > 0) {
		return QStringLiteral("%1.%2.%3")
			.arg(b.day(), 2, 10, QLatin1Char('0'))
			.arg(b.month(), 2, 10, QLatin1Char('0'))
			.arg(b.year());
	}
	return QStringLiteral("%1.%2")
		.arg(b.day(), 2, 10, QLatin1Char('0'))
		.arg(b.month(), 2, 10, QLatin1Char('0'));
}

MTPMessagesFilter filterForCategory(SharedMediaCategory category) {
	switch (category) {
	case SharedMediaCategory::Photos:
		return MTP_inputMessagesFilterPhotos();
	case SharedMediaCategory::Videos:
		return MTP_inputMessagesFilterVideo();
	case SharedMediaCategory::Files:
		return MTP_inputMessagesFilterDocument();
	case SharedMediaCategory::VoiceAndAudio:
		return MTP_inputMessagesFilterRoundVoice();
	case SharedMediaCategory::Links:
		return MTP_inputMessagesFilterUrl();
	case SharedMediaCategory::Gifs:
		return MTP_inputMessagesFilterGif();
	}
	return MTP_inputMessagesFilterEmpty();
}

} // namespace

AyuGramBackend::AyuGramBackend(QObject *parent)
: IShellBackend(parent)
, _contactsDebounce([=] { Q_EMIT contactsChanged(); })
, _contactUpdateDebounce([=] { flushPendingContactUpdates(); })
, _chatRefreshDebounce([=] { flushPendingChatRefreshes(); }) {
}

AyuGramBackend::~AyuGramBackend() {
	_sessionLifetime.destroy();
}

void AyuGramBackend::setNativeSettingsHandler(std::function<void()> handler) {
	_nativeSettingsHandler = std::move(handler);
}

void AyuGramBackend::setSession(Main::Session *session) {
	if (_session == session) {
		return;
	}
	_sessionLifetime.destroy();
	_historyRequested.clear();
	_loadingOlderChats.clear();
	_reachedStartChats.clear();
	_topicMsgIds.clear();
	_extraLoadedMsgIds.clear();
	_pendingPhotoSaves.clear();
	_savedMediaPaths.clear();
	_forumSubscribed.clear();
	_photoViews.clear();
	_docViews.clear();
	_userpics.clear();
	_thumbCache.clear();
	_waitingThumbnails.clear();
	_webPageRefs.clear();
	_peersWaitingAvatars.clear();
	_pendingContactUpdates.clear();
	_pendingChatRefreshes.clear();
	_peerOnlineCache.clear();
	_playingVoicePeer = 0;
	_playingVoiceMsg = 0;
	_playingVoiceActive = false;
	_playingVoiceProgress.clear();
	_session = session;

	if (!_session) {
		Q_EMIT contactsChanged();
		return;
	}

	// Silence native hidden host sounds & Windows native toasts so 2kGram SoundManager & PopupToast
	// own audio and popup notifications cleanly without duplicates.
	Core::App().settings().setDesktopNotify(false);
	Core::App().settings().setSoundNotify(false);

	const auto &ghost = AyuSettings::ghost(_session);
	_localStatus = ghost.isGhostModeActive()
		? OnlineStatus::Invisible
		: OnlineStatus::Online;

	// Request both main dialogs and Archived folder dialogs while native MainWindow stays hidden.
	_session->api().requestDialogs();
	_session->api().requestDialogs(_session->data().folder(Data::Folder::kId));
	// Preload cloud default notification settings so NotifySettings::isMuted(peer)
	// does not default to true for private chats/groups inheriting global defaults.
	_session->api().requestNotifySettings(MTP_inputNotifyUsers());
	_session->api().requestNotifySettings(MTP_inputNotifyChats());
	_session->api().requestNotifySettings(MTP_inputNotifyBroadcasts());

	_session->changes().peerUpdates(
		Data::PeerUpdate::Flag::Name
		| Data::PeerUpdate::Flag::Username
		| Data::PeerUpdate::Flag::OnlineStatus
		| Data::PeerUpdate::Flag::About
		| Data::PeerUpdate::Flag::Photo
		| Data::PeerUpdate::Flag::Notifications
		| Data::PeerUpdate::Flag::FullInfo
		| Data::PeerUpdate::Flag::Members
	) | rpl::on_next([=](const Data::PeerUpdate &update) {
		scheduleContactsRefresh();
		const PeerKey pid = static_cast<PeerKey>(update.peer->id.value);
		scheduleContactUpdate(pid);
		if (update.flags & Data::PeerUpdate::Flag::OnlineStatus) {
			if (const auto u = update.peer->asUser(); u && !u->isSelf() && !u->isBot()) {
				const bool nowOnline = u->lastseen().isOnline(base::unixtime::now());
				const auto prevIt = _peerOnlineCache.constFind(pid);
				const bool wasOnline = (prevIt != _peerOnlineCache.constEnd()) ? prevIt.value() : nowOnline;
				_peerOnlineCache.insert(pid, nowOnline);
				const auto &ns = _session->data().notifySettings();
				const bool mutedUser = ns.muteUnknown(u) ? false : ns.isMuted(u);
				if (!wasOnline && nowOnline && !mutedUser) {
					Q_EMIT contactCameOnline(pid);
				}
			}
		}
	}, _sessionLifetime);

	_session->changes().historyUpdates(
		Data::HistoryUpdate::Flag::UnreadView
		| Data::HistoryUpdate::Flag::MessageSent
		| Data::HistoryUpdate::Flag::OutboxRead
		| Data::HistoryUpdate::Flag::Folder
	) | rpl::on_next([=](const Data::HistoryUpdate &update) {
		scheduleContactsRefresh();
		const PeerKey pid = static_cast<PeerKey>(update.history->peer->id.value);
		if (update.flags & Data::HistoryUpdate::Flag::Folder) {
			scheduleContactUpdate(pid);
		}
		if (update.flags & (Data::HistoryUpdate::Flag::MessageSent
				| Data::HistoryUpdate::Flag::OutboxRead)) {
			scheduleChatRefresh(ChatKey{ pid, 0 });
			// Also refresh any open topic chats for this forum peer (e.g. newly sent local topic message)
			if (update.history->peer->isForum()) {
				for (auto it = _topicMsgIds.begin(); it != _topicMsgIds.end(); ++it) {
					if (it.key().peerId == pid) {
						// Scan recent blocks for any new local/server items belonging to this topic
						for (const auto &block : update.history->blocks) {
							for (const auto &elem : block->messages) {
								const auto item = elem->data();
								if (item->topicRootId().bare == it.key().topicRootId) {
									if (!it.value().contains(item->id.bare)) {
										it.value().append(item->id.bare);
									}
								}
							}
						}
						scheduleChatRefresh(it.key());
					}
				}
			}
		}
	}, _sessionLifetime);

	_session->changes().messageUpdates(
		Data::MessageUpdate::Flag::NewAdded
		| Data::MessageUpdate::Flag::Edited
		| Data::MessageUpdate::Flag::Destroyed
	) | rpl::on_next([=](const Data::MessageUpdate &update) {
		const auto item = update.item;
		const auto peerId = static_cast<PeerKey>(item->history()->peer->id.value);
		const MessageKey topicId = item->history()->peer->isForum() ? item->topicRootId().bare : 0;
		const ChatKey chatKey{ peerId, topicId };

		if (topicId != 0 && _topicMsgIds.contains(chatKey)) {
			auto &ids = _topicMsgIds[chatKey];
			if (!ids.contains(item->id.bare)) {
				ids.append(item->id.bare);
			}
		}

		if (update.flags & Data::MessageUpdate::Flag::NewAdded) {
			const auto msg = buildMessageItem(item);
			const auto peer = item->history()->peer;
			auto &ns = _session->data().notifySettings();
			if (ns.muteUnknown(peer)) {
				ns.request(peer);
			}
			const bool isMutedPeer = ns.muteUnknown(peer)
				? !peer->isUser()
				: ns.isMuted(peer);
			if (!item->out() && !item->isService() && !isMutedPeer) {
				const QString preview = !msg.text.isEmpty()
					? msg.text
					: (!msg.attachmentTitle.isEmpty() ? msg.attachmentTitle : QStringLiteral("Новое сообщение"));
				Q_EMIT incomingPopupRequested(chatKey, msg.senderName, preview);
			}
			scheduleChatRefresh(ChatKey{ peerId, 0 });
			if (topicId != 0) {
				scheduleChatRefresh(chatKey);
			}
			scheduleContactsRefresh();
		} else {
			scheduleChatRefresh(ChatKey{ peerId, 0 });
			if (topicId != 0) {
				scheduleChatRefresh(chatKey);
			}
		}
	}, _sessionLifetime);

	// Webpage previews resolve asynchronously (MTPDwebPagePending -> updateWebPage / resolveWebPages)
	// and do NOT emit MessageUpdate::Flag::Edited. Subscribe directly so link thumbnails appear live.
	_session->data().webPageUpdates(
	) | rpl::on_next([=](not_null<WebPageData*> page) {
		QSet<ChatKey> chatsToRefresh;
		const auto it = _webPageRefs.constFind(page->id);
		if (it != _webPageRefs.constEnd()) {
			for (const auto &ref : it.value()) {
				_thumbCache.remove(qMakePair(ref.first.peerId, ref.second));
				chatsToRefresh.insert(ref.first);
			}
		}
		if (const auto item = _session->data().findWebPageItem(page)) {
			const auto peerId = static_cast<PeerKey>(item->history()->peer->id.value);
			const MessageKey topicId = item->history()->peer->isForum() ? item->topicRootId().bare : 0;
			_thumbCache.remove(qMakePair(peerId, item->id.bare));
			chatsToRefresh.insert(ChatKey{ peerId, 0 });
			if (topicId != 0) {
				chatsToRefresh.insert(ChatKey{ peerId, topicId });
			}
		}
		for (const ChatKey &k : chatsToRefresh) {
			scheduleChatRefresh(k);
		}
	}, _sessionLifetime);

	// Outgoing messages confirmed via updateShortSentMessage attach MediaWebPage in
	// HistoryItem::updateSentContent() which fires itemResizeRequest (not MessageUpdate::Edited).
	_session->data().itemResizeRequest(
	) | rpl::on_next([=](not_null<const HistoryItem*> item) {
		const auto peerId = static_cast<PeerKey>(item->history()->peer->id.value);
		const MessageKey topicId = item->history()->peer->isForum() ? item->topicRootId().bare : 0;
		scheduleChatRefresh(ChatKey{ peerId, 0 });
		if (topicId != 0) {
			scheduleChatRefresh(ChatKey{ peerId, topicId });
		}
	}, _sessionLifetime);

	_session->data().itemDataChanges(
	) | rpl::on_next([=](not_null<HistoryItem*> item) {
		const auto peerId = static_cast<PeerKey>(item->history()->peer->id.value);
		const MessageKey topicId = item->history()->peer->isForum() ? item->topicRootId().bare : 0;
		scheduleChatRefresh(ChatKey{ peerId, 0 });
		if (topicId != 0) {
			scheduleChatRefresh(ChatKey{ peerId, topicId });
		}
	}, _sessionLifetime);

	_session->downloaderTaskFinished(
	) | rpl::on_next([=] {
		if (!_waitingThumbnails.isEmpty()) {
			QList<QPair<PeerKey, MessageKey>> doneKeys;
			for (auto it = _waitingThumbnails.constBegin(); it != _waitingThumbnails.constEnd(); ++it) {
				const auto &wt = it.value();
				Image *readyImg = nullptr;
				if (wt.isPhoto) {
					const auto pIt = _photoViews.constFind(wt.mediaId);
					if (pIt != _photoViews.constEnd() && pIt.value()) {
						readyImg = pIt.value()->image(Data::PhotoSize::Small);
					}
				} else {
					const auto dIt = _docViews.constFind(wt.mediaId);
					if (dIt != _docViews.constEnd() && dIt.value()) {
						if (wt.wantGood) {
							dIt.value()->goodThumbnailWanted();
							readyImg = dIt.value()->goodThumbnail();
						}
						if (!readyImg) {
							readyImg = dIt.value()->thumbnail();
						}
					}
				}
				if (readyImg) {
					const QImage scaled = fitThumbnailExact(readyImg->original(), wt.targetSize);
					if (!scaled.isNull()) {
						if (_thumbCache.size() >= 512) {
							_thumbCache.clear();
						}
						_thumbCache.insert(it.key(), CachedThumb{ wt.mediaId, scaled });
						Q_EMIT messageThumbnailReady(wt.peerId, wt.msgId, scaled);
					}
					doneKeys.append(it.key());
				}
			}
			for (const auto &k : doneKeys) {
				_waitingThumbnails.remove(k);
			}
		}
		if (!_peersWaitingAvatars.isEmpty()) {
			QSet<PeerKey> stillWaiting;
			for (PeerKey pid : _peersWaitingAvatars) {
				if (const auto peer = _session->data().peerLoaded(PeerId(pid))) {
					auto &view = _userpics[pid];
					if (const auto cloud = peer->userpicCloudImage(view); cloud && !cloud->isNull()) {
						scheduleContactUpdate(pid);
						continue;
					}
					if (peer->hasUserpic()) {
						stillWaiting.insert(pid);
					}
				}
			}
			_peersWaitingAvatars = std::move(stillWaiting);
		}
		if (!_pendingPhotoSaves.isEmpty()) {
			QVector<PendingPhotoSave> remaining;
			for (const auto &req : _pendingPhotoSaves) {
				const auto it = _photoViews.constFind(req.photoId);
				if (it != _photoViews.constEnd() && it.value()
					&& it.value()->image(Data::PhotoSize::Large)) {
					if (it.value()->saveToFile(req.destPath)) {
						_savedMediaPaths.insert(qMakePair(req.peerId, req.msgId), req.destPath);
					}
				} else {
					remaining.append(req);
				}
			}
			_pendingPhotoSaves = std::move(remaining);
		}
	}, _sessionLifetime);

	Media::Player::instance()->updatedNotifier(
	) | rpl::on_next([=](const Media::Player::TrackState &state) {
		if (state.id.type() != AudioMsgId::Type::Voice) {
			return;
		}
		const auto ctx = state.id.contextId();
		const PeerKey newPeer = static_cast<PeerKey>(ctx.peer.value);
		const MessageKey newMsg = ctx.msg.bare;
		const bool stopped = Media::Player::IsStoppedOrStopping(state.state);
		const bool playing = Media::Player::ShowPauseIcon(state.state);

		const PeerKey prevPeer = _playingVoicePeer;
		const MessageKey prevMsg = _playingVoiceMsg;
		const bool prevActive = _playingVoiceActive;

		QString progress;
		if (!stopped && state.frequency > 0 && state.length > 0) {
			const int64 curSec = state.position / state.frequency;
			const int64 totSec = state.length / state.frequency;
			progress = QStringLiteral("%1 / %2")
				.arg(formatDurationSec(curSec), formatDurationSec(totSec));
		}

		const bool trackOrStateChanged = (newPeer != prevPeer)
			|| (newMsg != prevMsg)
			|| (playing != prevActive)
			|| stopped;

		if (stopped) {
			_playingVoicePeer = 0;
			_playingVoiceMsg = 0;
			_playingVoiceActive = false;
			_playingVoiceProgress.clear();
		} else {
			_playingVoicePeer = newPeer;
			_playingVoiceMsg = newMsg;
			_playingVoiceActive = playing;
			_playingVoiceProgress = progress;
		}

		const auto now = crl::now();
		if (trackOrStateChanged || (now - _lastVoiceUiUpdate >= kVoiceProgressThrottleMs)) {
			_lastVoiceUiUpdate = now;
			if (prevPeer != 0 && prevMsg != 0 && (prevPeer != newPeer || prevMsg != newMsg)) {
				Q_EMIT voicePlaybackStateChanged(prevPeer, prevMsg, false, QString());
			}
			if (stopped) {
				if (newPeer != 0 && newMsg != 0) {
					Q_EMIT voicePlaybackStateChanged(newPeer, newMsg, false, QString());
				}
			} else if (newPeer != 0 && newMsg != 0) {
				Q_EMIT voicePlaybackStateChanged(newPeer, newMsg, playing, progress);
			}
		}
	}, _sessionLifetime);

	AyuSettings::ghost(_session).ghostModeActiveChanges(
	) | rpl::on_next([=](bool active) {
		_localStatus = active ? OnlineStatus::Invisible : OnlineStatus::Online;
		Q_EMIT selfStatusChanged(_localStatus, active);
	}, _sessionLifetime);

	Q_EMIT selfStatusChanged(_localStatus, ghostModeActive());
	Q_EMIT soundNotificationsChanged(soundNotificationsEnabled());
	Q_EMIT contactsChanged();
	Q_EMIT sessionConnected();
}

void AyuGramBackend::scheduleContactsRefresh() {
	if (!_contactsDebounce.isActive()) {
		_contactsDebounce.callOnce(kContactsRefreshDebounceMs);
	}
}

void AyuGramBackend::scheduleContactUpdate(PeerKey peerId) {
	if (peerId == 0) return;
	_pendingContactUpdates.insert(peerId);
	if (!_contactUpdateDebounce.isActive()) {
		_contactUpdateDebounce.callOnce(kContactUpdateDebounceMs);
	}
}

void AyuGramBackend::flushPendingContactUpdates() {
	const auto peers = _pendingContactUpdates;
	_pendingContactUpdates.clear();
	for (PeerKey pid : peers) {
		Q_EMIT contactUpdated(pid);
	}
}

void AyuGramBackend::scheduleChatRefresh(const ChatKey &chat) {
	if (!chat.isValid()) return;
	_pendingChatRefreshes.insert(chat);
	if (!_chatRefreshDebounce.isActive()) {
		_chatRefreshDebounce.callOnce(kChatRefreshDebounceMs);
	}
}

void AyuGramBackend::flushPendingChatRefreshes() {
	const auto chats = _pendingChatRefreshes;
	_pendingChatRefreshes.clear();
	for (const ChatKey &k : chats) {
		Q_EMIT messageUpdated(k, MessageItem{});
	}
}

PeerKey AyuGramBackend::selfPeerId() const {
	if (!_session) return 0;
	return static_cast<PeerKey>(_session->userPeerId().value);
}

QString AyuGramBackend::selfDisplayName() const {
	if (!_session) return QStringLiteral("2kGram");
	return _session->user()->name();
}

QString AyuGramBackend::selfUinOrHandle() const {
	if (!_session) return QStringLiteral("2kGram");
	const auto u = _session->user()->username();
	if (!u.isEmpty()) {
		return QStringLiteral("@%1").arg(u);
	}
	const auto phone = _session->user()->phone();
	return !phone.isEmpty() ? phone : _session->user()->name();
}

OnlineStatus AyuGramBackend::selfStatus() const {
	if (_session && AyuSettings::ghost(_session).isGhostModeActive()) {
		return (_localStatus == OnlineStatus::InvisibleForAll)
			? OnlineStatus::InvisibleForAll
			: OnlineStatus::Invisible;
	}
	return _localStatus;
}

bool AyuGramBackend::ghostModeActive() const {
	if (!_session) return false;
	return AyuSettings::ghost(_session).isGhostModeActive();
}

bool AyuGramBackend::soundNotificationsEnabled() const {
	return _soundEnabled;
}

void AyuGramBackend::setSoundNotificationsEnabled(bool enabled) {
	if (_soundEnabled == enabled) return;
	_soundEnabled = enabled;
	Q_EMIT soundNotificationsChanged(enabled);
}

void AyuGramBackend::playLocalSoundFile(const QString &filePath) {
	if (filePath.isEmpty() || !QFileInfo::exists(filePath)) {
		return;
	}
	bool played = false;
	_sfxTrack = Media::Audio::Current().createTrack();
	if (_sfxTrack) {
		_sfxTrack->fillFromFile(filePath);
		if (!_sfxTrack->failed()) {
			const int vol = Core::App().settings().notificationsVolume();
			const float64 gain = (vol > 0) ? (float64(vol) / 100.0) : 1.0;
			_sfxTrack->playOnce(gain);
			played = true;
		}
	}
#ifdef Q_OS_WIN
	if (!played && filePath.endsWith(QStringLiteral(".wav"), Qt::CaseInsensitive)) {
		const std::wstring wpath = QDir::toNativeSeparators(filePath).toStdWString();
		::PlaySoundW(wpath.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
	}
#else
	Q_UNUSED(played);
#endif
}

QImage AyuGramBackend::resolveAvatar(not_null<PeerData*> peer) const {
	constexpr int kAvatarSize = 64;
	if (peer->isSelf()) {
		QImage img(kAvatarSize, kAvatarSize, QImage::Format_ARGB32_Premultiplied);
		img.fill(Qt::transparent);
		QPainter p(&img);
		p.setRenderHint(QPainter::Antialiasing, true);
		QLinearGradient grad(0, 0, 0, kAvatarSize);
		grad.setColorAt(0.0, QColor(0x54, 0xA9, 0xEB));
		grad.setColorAt(1.0, QColor(0x2B, 0x7A, 0xC9));
		p.fillRect(0, 0, kAvatarSize, kAvatarSize, grad);

		// Crisp white bookmark glyph centered inside the square avatar.
		QPainterPath bookmark;
		bookmark.moveTo(21, 15);
		bookmark.lineTo(43, 15);
		bookmark.lineTo(43, 49);
		bookmark.lineTo(32, 40);
		bookmark.lineTo(21, 49);
		bookmark.closeSubpath();
		p.setPen(Qt::NoPen);
		p.setBrush(Qt::white);
		p.drawPath(bookmark);
		return img;
	}

	const PeerKey pid = static_cast<PeerKey>(peer->id.value);
	if (_userpics.size() >= kMaxUserpicsCached) {
		_userpics.clear();
	}
	auto &view = _userpics[pid];
	peer->loadUserpic();
	if (const auto cloud = peer->userpicCloudImage(view); cloud && !cloud->isNull()) {
		return fitThumbnailExact(*cloud, QSize(kAvatarSize, kAvatarSize));
	}
	if (peer->hasUserpic()) {
		_peersWaitingAvatars.insert(pid);
	}

	// Render a true edge-to-edge square fallback avatar (AyuGram's EmptyUserpic::paintSquare
	// delegates to AyuUserpic::PaintShape which still draws a circle).
	const auto colors = Ui::EmptyUserpic::UserpicColor(Ui::EmptyUserpic::ColorIndex(peer->id.value));
	QImage img(kAvatarSize, kAvatarSize, QImage::Format_ARGB32_Premultiplied);
	img.fill(Qt::transparent);
	QPainter p(&img);
	p.setRenderHint(QPainter::Antialiasing, true);
	p.setRenderHint(QPainter::TextAntialiasing, true);
	QLinearGradient grad(0, 0, 0, kAvatarSize);
	grad.setColorAt(0.0, colors.color1->c);
	grad.setColorAt(1.0, colors.color2->c);
	p.fillRect(0, 0, kAvatarSize, kAvatarSize, grad);

	QString initials;
	const QStringList words = peer->name().trimmed().split(
		QRegularExpression(QStringLiteral("\\s+")),
		Qt::SkipEmptyParts);
	const auto firstChar = [](const QString &word) -> QString {
		for (int i = 0; i < word.size(); ++i) {
			if (word[i].isLetterOrNumber()) {
				return QString(word[i]).toUpper();
			}
		}
		return word.isEmpty() ? QString() : word.left(1).toUpper();
	};
	if (!words.isEmpty()) {
		initials = firstChar(words.first());
		if (words.size() > 1) {
			initials += firstChar(words.last());
		}
	}
	if (initials.isEmpty()) {
		initials = QStringLiteral("?");
	}
	QFont f(QStringLiteral("Tahoma"));
	f.setPixelSize(initials.size() > 1 ? 24 : 28);
	f.setBold(true);
	p.setFont(f);
	p.setPen(Qt::white);
	p.drawText(QRect(0, 0, kAvatarSize, kAvatarSize), Qt::AlignCenter, initials);
	return img;
}

ContactItem AyuGramBackend::buildPeerContactItem(not_null<PeerData*> peer, bool withAvatar) const {
	ContactItem c;
	c.peerId = static_cast<PeerKey>(peer->id.value);
	c.isSelf = peer->isSelf();
	c.isForum = !peer->isSelf() && peer->isForum();
	c.isMuted = false;
	if (_session) {
		const auto &ns = _session->data().notifySettings();
		c.isMuted = ns.muteUnknown(peer) ? !peer->isUser() : ns.isMuted(peer);
	}
	c.displayName = peer->isSelf() ? QStringLiteral("Saved Messages") : peer->name();
	if (!peer->isSelf()) {
		if (const auto u = peer->username(); !u.isEmpty()) {
			c.username = QStringLiteral("@%1").arg(u);
		}
	} else {
		c.username = QStringLiteral("Saved Messages");
	}
	c.about = peer->about();
	if (withAvatar) {
		c.avatar = resolveAvatar(peer);
	}

	if (peer->isSelf()) {
		c.kind = ContactKind::User;
		c.groupName = QStringLiteral("Friends");
		c.status = OnlineStatus::Online;
		c.statusText = QStringLiteral("Избранное");
	} else if (const auto user = peer->asUser()) {
		c.phone = user->phone();
		c.birthdayText = formatBirthday(user->birthday());
		c.commonChatsCount = user->commonChatsCount();
		if (user->isBot()) {
			c.kind = ContactKind::Bot;
			c.groupName = QStringLiteral("Bots");
			c.status = OnlineStatus::Online;
			c.statusText = QStringLiteral("Bot");
		} else {
			c.kind = ContactKind::User;
			c.groupName = user->isContact()
				? QStringLiteral("Friends")
				: QStringLiteral("Contacts");
			const auto now = base::unixtime::now();
			const auto ls = user->lastseen();
			if (ls.isOnline(now)) {
				c.status = OnlineStatus::Online;
				c.statusText = QStringLiteral("В сети");
				_peerOnlineCache.insert(c.peerId, true);
			} else if (ls.isRecently()) {
				c.status = OnlineStatus::Away;
				c.statusText = QStringLiteral("Был(а) недавно");
				_peerOnlineCache.insert(c.peerId, false);
			} else {
				c.status = OnlineStatus::Offline;
				c.statusText = QStringLiteral("Не в сети");
				_peerOnlineCache.insert(c.peerId, false);
			}
		}
	} else if (const auto channel = peer->asChannel()) {
		c.membersCount = channel->membersCount();
		if (channel->isBroadcast()) {
			c.kind = ContactKind::Channel;
			c.groupName = QStringLiteral("Channels");
			c.status = OnlineStatus::Online;
			c.statusText = QStringLiteral("Канал");
			c.isReadOnlyChannel = !channel->canPostMessages();
		} else {
			c.kind = ContactKind::Group;
			c.groupName = QStringLiteral("Groups");
			c.status = OnlineStatus::Online;
			c.statusText = c.isForum ? QStringLiteral("Форум") : QStringLiteral("Группа");
		}
	} else if (const auto chat = peer->asChat()) {
		c.kind = ContactKind::Group;
		c.groupName = QStringLiteral("Groups");
		c.status = OnlineStatus::Online;
		c.statusText = QStringLiteral("Группа");
		c.membersCount = chat->count;
	}
	return c;
}

ContactItem AyuGramBackend::buildContactItem(not_null<History*> history, bool forceArchived, bool withAvatar) const {
	ContactItem c = buildPeerContactItem(history->peer, withAvatar);
	c.unreadCount = history->unreadCount();
	c.hasIncomingFlash = (c.unreadCount > 0) && !c.isMuted;
	c.isArchived = forceArchived || (history->folder() != nullptr);
	if (c.isArchived) {
		c.groupName = QStringLiteral("Архив");
	}
	return c;
}

QVector<ContactItem> AyuGramBackend::contacts() const {
	QVector<ContactItem> out;
	if (!_session) return out;

	QSet<PeerKey> seen;
	const auto mainList = _session->data().chatsList()->indexed();
	int count = 0;
	for (const auto &row : mainList->all()) {
		if (count >= kMaxContactsLoaded) break;
		if (const auto history = row->history()) {
			const PeerKey pid = static_cast<PeerKey>(history->peer->id.value);
			if (!seen.contains(pid)) {
				seen.insert(pid);
				out.append(buildContactItem(history, false, false));
				++count;
			}
		}
	}

	if (const auto archivedFolder = _session->data().folderLoaded(Data::Folder::kId)) {
		const auto archList = archivedFolder->chatsList()->indexed();
		int archCount = 0;
		for (const auto &row : archList->all()) {
			if (archCount >= kMaxArchivedLoaded) break;
			if (const auto history = row->history()) {
				const PeerKey pid = static_cast<PeerKey>(history->peer->id.value);
				if (!seen.contains(pid)) {
					seen.insert(pid);
					out.append(buildContactItem(history, true, false));
					++archCount;
				}
			}
		}
	}

	return out;
}

ContactItem AyuGramBackend::contact(PeerKey peerId) const {
	if (_session && peerId != 0) {
		if (const auto history = _session->data().historyLoaded(PeerId(peerId))) {
			return buildContactItem(history, false, true);
		}
		if (const auto peer = _session->data().peerLoaded(PeerId(peerId))) {
			return buildPeerContactItem(peer, true);
		}
		const auto history = _session->data().history(PeerId(peerId));
		return buildContactItem(history, false, true);
	}
	ContactItem fallback;
	fallback.peerId = peerId;
	fallback.displayName = QStringLiteral("Unknown");
	return fallback;
}

QVector<TopicItem> AyuGramBackend::topics(PeerKey peerId) const {
	QVector<TopicItem> out;
	if (!_session || peerId == 0) return out;
	const auto peer = _session->data().peerLoaded(PeerId(peerId));
	if (!peer || !peer->isForum()) return out;
	const auto forum = peer->forum();
	if (!forum) return out;

	for (const auto &row : forum->topicsList()->indexed()->all()) {
		if (const auto topic = row->topic()) {
			TopicItem t;
			t.peerId = peerId;
			t.topicRootId = topic->rootId().bare;
			t.title = topic->title().isEmpty()
				? (topic->isGeneral() ? QStringLiteral("Общий") : QStringLiteral("Ветка #%1").arg(t.topicRootId))
				: topic->title();
			t.unreadCount = topic->replies() ? topic->replies()->displayedUnreadCount() : 0;
			t.isPinned = topic->isPinnedDialog(FilterId());
			t.isClosed = topic->closed();
			t.isGeneral = topic->isGeneral();
			t.iconColor = topicColorFromId(topic->colorId());
			out.append(t);
		}
	}
	return out;
}

void AyuGramBackend::requestTopics(PeerKey peerId) {
	if (!_session || peerId == 0) return;
	const auto peer = _session->data().peerLoaded(PeerId(peerId));
	if (!peer || !peer->isForum()) return;
	const auto forum = peer->forum();
	if (!forum) return;

	if (!_forumSubscribed.contains(peerId)) {
		_forumSubscribed.insert(peerId);
		forum->chatsListChanges(
		) | rpl::on_next([=] {
			Q_EMIT topicsChanged(peerId);
		}, _sessionLifetime);
	}
	forum->requestTopics();
}

void AyuGramBackend::loadTopicSlice(const ChatKey &chat, MessageKey offsetId, int limit, bool isOlder) const {
	if (!_session || !chat.isTopic()) return;
	const auto peer = _session->data().peerLoaded(PeerId(chat.peerId));
	if (!peer) return;

	const auto self = const_cast<AyuGramBackend*>(this);
	const auto weakSession = base::make_weak(_session);

	_session->api().request(MTPmessages_GetReplies(
		peer->input(),
		MTP_int(chat.topicRootId),
		MTP_int(offsetId),
		MTP_int(0),
		MTP_int(0),
		MTP_int(limit),
		MTP_int(0),
		MTP_int(0),
		MTP_long(0)
	)).done([=](const MTPmessages_Messages &result) {
		if (isOlder) {
			self->_loadingOlderChats.remove(chat);
		}
		const auto s = weakSession.get();
		if (!s) return;

		bool emptyOrComplete = false;
		auto &ids = self->_topicMsgIds[chat];
		const int prevCount = ids.size();

		const auto process = [&](const MTPVector<MTPMessage> &msgs,
			const MTPVector<MTPChat> &chats,
			const MTPVector<MTPUser> &users,
			bool isFull) {
			s->data().processUsers(users);
			s->data().processChats(chats);
			if (isFull || msgs.v.isEmpty()) {
				emptyOrComplete = true;
			}
			for (const auto &m : msgs.v) {
				if (const auto item = s->data().addNewMessage(m, MessageFlags(), NewMessageType::Existing)) {
					if (!ids.contains(item->id.bare)) {
						ids.append(item->id.bare);
					}
				}
			}
		};

		result.match([&](const MTPDmessages_messages &data) {
			process(data.vmessages(), data.vchats(), data.vusers(), true);
		}, [&](const MTPDmessages_messagesSlice &data) {
			process(data.vmessages(), data.vchats(), data.vusers(), false);
		}, [&](const MTPDmessages_channelMessages &data) {
			process(data.vmessages(), data.vchats(), data.vusers(), false);
		}, [&](const MTPDmessages_messagesNotModified &) {
			emptyOrComplete = true;
		});

		std::sort(ids.begin(), ids.end());
		if (emptyOrComplete || (isOlder && ids.size() == prevCount)) {
			self->_reachedStartChats.insert(chat);
		}
		self->scheduleChatRefresh(chat);
	}).fail([=](const MTP::Error &) {
		if (isOlder) {
			self->_loadingOlderChats.remove(chat);
		} else {
			self->_historyRequested.remove(chat);
		}
		self->scheduleChatRefresh(chat);
	}).send();
}

void AyuGramBackend::ensureHistoryLoaded(const ChatKey &chat) const {
	if (!_session || !chat.isValid()) return;
	if (_historyRequested.contains(chat)) {
		return;
	}
	_historyRequested.insert(chat);

	if (chat.isTopic()) {
		loadTopicSlice(chat, 0, kInitialHistorySlice, false);
		return;
	}

	const auto history = _session->data().history(PeerId(chat.peerId));
	const auto self = const_cast<AyuGramBackend*>(this);
	const auto weakSession = base::make_weak(_session);
	_session->api().request(MTPmessages_GetHistory(
		history->peer->input(),
		MTP_int(0),
		MTP_int(0),
		MTP_int(0),
		MTP_int(kInitialHistorySlice),
		MTP_int(0),
		MTP_int(0),
		MTP_long(0)
	)).done([=](const MTPmessages_Messages &result) {
		const auto s = weakSession.get();
		if (!s) return;
		const auto process = [&](const MTPVector<MTPMessage> &msgs,
			const MTPVector<MTPChat> &chats,
			const MTPVector<MTPUser> &users) {
			s->data().processUsers(users);
			s->data().processChats(chats);
			history->addNewerSlice(msgs.v);
		};
		result.match([&](const MTPDmessages_messages &data) {
			process(data.vmessages(), data.vchats(), data.vusers());
			self->_reachedStartChats.insert(chat);
		}, [&](const MTPDmessages_messagesSlice &data) {
			process(data.vmessages(), data.vchats(), data.vusers());
			if (data.vmessages().v.isEmpty()) {
				self->_reachedStartChats.insert(chat);
			}
		}, [&](const MTPDmessages_channelMessages &data) {
			process(data.vmessages(), data.vchats(), data.vusers());
			if (data.vmessages().v.isEmpty()) {
				self->_reachedStartChats.insert(chat);
			}
		}, [&](const MTPDmessages_messagesNotModified &) {
		});
		self->scheduleChatRefresh(chat);
	}).fail([=](const MTP::Error &) {
		self->_historyRequested.remove(chat);
	}).send();
}

QImage AyuGramBackend::resolveDocumentThumbnail(DocumentData *doc, FullMsgId origin, const QSize &targetSize) const {
	if (!doc || !targetSize.isValid()) return QImage();
	if (!doc->hasThumbnail() && !doc->sticker()) {
		return QImage();
	}
	if (_docViews.size() >= kMaxMediaViewsCached) {
		_docViews.clear();
	}
	auto &view = _docViews[doc->id];
	if (!view) {
		view = doc->createMediaView();
	}
	if (!view->thumbnail() && doc->hasThumbnail()) {
		view->thumbnailWanted(origin);
	}
	Image *img = nullptr;
	if (doc->isVideoFile() || doc->isAnimation() || doc->isVideoMessage()) {
		view->goodThumbnailWanted();
		img = view->goodThumbnail();
	}
	if (!img) img = view->thumbnail();
	if (!img) img = view->thumbnailInline();
	return img ? fitThumbnailExact(img->original(), targetSize) : QImage();
}

QImage AyuGramBackend::resolveThumbnail(not_null<HistoryItem*> item, const QSize &targetSize) const {
	const auto media = item->media();
	if (!media || !targetSize.isValid()) return QImage();

	const auto peerKey = static_cast<PeerKey>(item->history()->peer->id.value);
	const MessageKey msgKey = item->id.bare;
	const auto cacheKey = qMakePair(peerKey, msgKey);
	const auto origin = item->fullId();

	if (const auto photo = media->photo(); photo && !photo->isNull()) {
		if (const auto cached = _thumbCache.constFind(cacheKey);
			cached != _thumbCache.constEnd()
			&& cached.value().mediaId == photo->id
			&& cached.value().image.size() == targetSize) {
			return cached.value().image;
		}
		if (_photoViews.size() >= kMaxMediaViewsCached) {
			_photoViews.clear();
		}
		auto &view = _photoViews[photo->id];
		if (!view) {
			view = photo->createMediaView();
		}
		if (Image *smallImg = view->image(Data::PhotoSize::Small)) {
			const QImage scaled = fitThumbnailExact(smallImg->original(), targetSize);
			if (!scaled.isNull()) {
				if (_thumbCache.size() >= 512) _thumbCache.clear();
				_thumbCache.insert(cacheKey, CachedThumb{ photo->id, scaled });
				_waitingThumbnails.remove(cacheKey);
			}
			return scaled;
		}
		view->wanted(Data::PhotoSize::Small, origin);
		_waitingThumbnails.insert(cacheKey, WaitingThumbnail{
			peerKey,
			msgKey,
			targetSize,
			photo->id,
			true,
			false,
		});
		Image *fallback = view->image(Data::PhotoSize::Thumbnail);
		if (!fallback) fallback = view->thumbnailInline();
		return fallback ? fitThumbnailExact(fallback->original(), targetSize) : QImage();
	}

	if (const auto doc = media->document()) {
		if (!doc->hasThumbnail() && !doc->sticker()) {
			return QImage();
		}
		if (const auto cached = _thumbCache.constFind(cacheKey);
			cached != _thumbCache.constEnd()
			&& cached.value().mediaId == doc->id
			&& cached.value().image.size() == targetSize) {
			return cached.value().image;
		}
		if (_docViews.size() >= kMaxMediaViewsCached) {
			_docViews.clear();
		}
		auto &view = _docViews[doc->id];
		if (!view) {
			view = doc->createMediaView();
		}
		const bool wantGood = doc->isVideoFile() || doc->isAnimation() || doc->isVideoMessage();
		if (wantGood) {
			view->goodThumbnailWanted();
		}
		Image *ready = wantGood ? view->goodThumbnail() : nullptr;
		if (!ready) ready = view->thumbnail();
		if (ready) {
			const QImage scaled = fitThumbnailExact(ready->original(), targetSize);
			if (!scaled.isNull()) {
				if (_thumbCache.size() >= 512) _thumbCache.clear();
				_thumbCache.insert(cacheKey, CachedThumb{ doc->id, scaled });
				_waitingThumbnails.remove(cacheKey);
			}
			return scaled;
		}
		if (doc->hasThumbnail()) {
			view->thumbnailWanted(origin);
		}
		if (doc->hasThumbnail() || wantGood) {
			_waitingThumbnails.insert(cacheKey, WaitingThumbnail{
				peerKey,
				msgKey,
				targetSize,
				doc->id,
				false,
				wantGood,
			});
		}
		Image *fallback = view->thumbnailInline();
		return fallback ? fitThumbnailExact(fallback->original(), targetSize) : QImage();
	}

	return QImage();
}

MessageItem AyuGramBackend::buildMessageItem(not_null<HistoryItem*> item) const {
	MessageItem msg;
	msg.id = item->id.bare;
	msg.peerId = static_cast<PeerKey>(item->history()->peer->id.value);
	msg.topicRootId = item->history()->peer->isForum() ? item->topicRootId().bare : 0;
	msg.senderName = item->from()->name();
	const auto origText = item->originalText();
	msg.text = origText.text;
	msg.entities.reserve(origText.entities.size());
	for (const auto &ent : origText.entities) {
		TextEntityKind kind;
		switch (ent.type()) {
		case EntityType::Bold: kind = TextEntityKind::Bold; break;
		case EntityType::Italic: kind = TextEntityKind::Italic; break;
		case EntityType::Underline: kind = TextEntityKind::Underline; break;
		case EntityType::StrikeOut: kind = TextEntityKind::StrikeOut; break;
		case EntityType::Code: kind = TextEntityKind::Code; break;
		case EntityType::Pre: kind = TextEntityKind::Pre; break;
		case EntityType::Blockquote: kind = TextEntityKind::Blockquote; break;
		case EntityType::Spoiler: kind = TextEntityKind::Spoiler; break;
		case EntityType::Url: kind = TextEntityKind::Url; break;
		case EntityType::CustomUrl: kind = TextEntityKind::CustomUrl; break;
		default: continue;
		}
		if (ent.offset() < 0 || ent.length() <= 0) {
			continue;
		}
		MessageEntity me;
		me.kind = kind;
		me.offset = ent.offset();
		me.length = ent.length();
		me.data = ent.data();
		msg.entities.append(std::move(me));
	}
	msg.timestamp = QDateTime::fromSecsSinceEpoch(item->date());
	msg.outgoing = item->out();
	msg.isDeleted = item->isDeleted();
	msg.isEdited = (item->Get<HistoryMessageEdited>() != nullptr)
		|| AyuMessages::hasRevisions(item);
	msg.isRead = !item->unread(item->history());

	const auto rt = item->replyTo();
	if (rt.messageId) {
		const auto replied = item->history()->owner().message(rt.messageId);
		if (replied) {
			msg.replySender = replied->from()->name();
		}
		if (!rt.quote.text.isEmpty()) {
			msg.isQuote = true;
			QString q = rt.quote.text;
			if (q.size() > 140) {
				q = q.left(140) + QStringLiteral("...");
			}
			msg.replyPreview = q;
		} else if (replied) {
			QString prev = replied->originalText().text;
			if (prev.size() > 72) {
				prev = prev.left(72) + QStringLiteral("...");
			}
			msg.replyPreview = prev;
		}
	}

	if (const auto media = item->media()) {
		if (const auto wp = media->webpage()) {
			if (_webPageRefs.size() >= 1024) {
				_webPageRefs.clear();
			}
			auto &refs = _webPageRefs[wp->id];
			const auto addRef = [&](const ChatKey &ck) {
				const auto pair = qMakePair(ck, msg.id);
				if (!refs.contains(pair)) {
					refs.append(pair);
				}
			};
			addRef(ChatKey{ msg.peerId, 0 });
			if (msg.topicRootId != 0) {
				addRef(ChatKey{ msg.peerId, msg.topicRootId });
			}
		}
		if (const auto photo = media->photo(); photo && !photo->isNull()) {
			msg.attachmentKind = AttachmentKind::Photo;
			if (const auto wp = media->webpage()) {
				const QString site = wp->displayedSiteName();
				if (!wp->title.isEmpty()) {
					msg.attachmentTitle = wp->title;
					msg.attachmentMeta = site;
				} else if (!site.isEmpty()) {
					msg.attachmentTitle = site;
				} else {
					msg.attachmentTitle = QStringLiteral("Открыть фото");
				}
			} else {
				msg.attachmentTitle = QStringLiteral("Открыть фото");
			}
			QSize orig(photo->width(), photo->height());
			if (orig.width() <= 0 || orig.height() <= 0) {
				const auto &loc = photo->location(Data::PhotoSize::Small);
				orig = QSize(loc.width(), loc.height());
			}
			msg.thumbnailSize = computePreviewDisplaySize(orig, 170, 125, QSize(160, 110));
			msg.thumbnail = resolveThumbnail(item, msg.thumbnailSize);
		} else if (const auto doc = media->document()) {
			if (doc->isVoiceMessage()) {
				msg.attachmentKind = AttachmentKind::Voice;
				msg.attachmentTitle = QStringLiteral("Голосовое сообщение");
				msg.attachmentMeta = formatDurationSec(doc->duration() / 1000);
				if (msg.peerId == _playingVoicePeer && msg.id == _playingVoiceMsg) {
					msg.isVoicePlaying = _playingVoiceActive;
					msg.voiceProgressText = _playingVoiceProgress;
				}
			} else if (doc->isVideoMessage() || doc->isVideoFile() || doc->isAnimation()) {
				msg.attachmentKind = AttachmentKind::Video;
				msg.attachmentTitle = doc->isVideoMessage()
					? QStringLiteral("Видеосообщение")
					: (doc->isAnimation()
						? QStringLiteral("GIF / Анимация")
						: (doc->filename().isEmpty() ? QStringLiteral("Видео") : doc->filename()));
				const QString dur = doc->duration() > 0 ? formatDurationSec(doc->duration() / 1000) : QString();
				const QString sz = formatFileSize(doc->size);
				if (!dur.isEmpty() && !sz.isEmpty()) {
					msg.attachmentMeta = QStringLiteral("%1, %2").arg(dur, sz);
				} else {
					msg.attachmentMeta = !dur.isEmpty() ? dur : sz;
				}
				const int maxDimW = doc->isVideoMessage() ? 104 : 170;
				const int maxDimH = doc->isVideoMessage() ? 104 : 125;
				QSize orig = doc->dimensions;
				if (orig.width() <= 0 || orig.height() <= 0) {
					const auto &tloc = doc->thumbnailLocation();
					orig = QSize(tloc.width(), tloc.height());
				}
				const QSize fb = doc->isVideoMessage() ? QSize(104, 104) : QSize(160, 100);
				msg.thumbnailSize = computePreviewDisplaySize(orig, maxDimW, maxDimH, fb);
				msg.thumbnail = resolveThumbnail(item, msg.thumbnailSize);
			} else if (doc->sticker()) {
				msg.attachmentKind = AttachmentKind::Sticker;
				msg.attachmentTitle = doc->sticker()->alt.isEmpty()
					? QStringLiteral("Стикер")
					: doc->sticker()->alt;
				QSize orig = doc->dimensions;
				if (orig.width() <= 0 || orig.height() <= 0) {
					const auto &tloc = doc->thumbnailLocation();
					orig = QSize(tloc.width(), tloc.height());
				}
				msg.thumbnailSize = computePreviewDisplaySize(orig, 96, 96, QSize(96, 96));
				msg.thumbnail = resolveThumbnail(item, msg.thumbnailSize);
			} else {
				msg.attachmentKind = AttachmentKind::File;
				msg.attachmentTitle = doc->filename().isEmpty()
					? QStringLiteral("Файл")
					: doc->filename();
				msg.attachmentMeta = formatFileSize(doc->size);
				if (doc->hasThumbnail()) {
					const auto &tloc = doc->thumbnailLocation();
					QSize orig = doc->dimensions.isValid() ? doc->dimensions : QSize(tloc.width(), tloc.height());
					msg.thumbnailSize = computePreviewDisplaySize(orig, 140, 100, QSize(120, 90));
					msg.thumbnail = resolveThumbnail(item, msg.thumbnailSize);
				}
			}
		}
	}

	for (const auto &r : item->reactions()) {
		if (const auto emoji = r.id.emoji(); !emoji.isEmpty()) {
			msg.reactions.append({ emoji, r.count, r.my });
		}
	}

	return msg;
}

QVector<MessageItem> AyuGramBackend::messages(const ChatKey &chat) const {
	QVector<MessageItem> out;
	if (!_session || !chat.isValid()) return out;

	ensureHistoryLoaded(chat);

	if (chat.isTopic()) {
		const auto ids = _topicMsgIds.value(chat);
		for (MessageKey mid : ids) {
			if (const auto item = _session->data().message(PeerId(chat.peerId), MsgId(mid))) {
				out.append(buildMessageItem(item));
			}
		}
		return out;
	}

	const auto history = _session->data().history(PeerId(chat.peerId));
	const auto extraIds = _extraLoadedMsgIds.value(chat);
	if (extraIds.isEmpty()) {
		for (const auto &block : history->blocks) {
			for (const auto &elem : block->messages) {
				out.append(buildMessageItem(elem->data()));
			}
		}
		return out;
	}

	QMap<MessageKey, HistoryItem*> sorted;
	for (const auto &block : history->blocks) {
		for (const auto &elem : block->messages) {
			const auto item = elem->data();
			sorted.insert(item->id.bare, item);
		}
	}
	for (MessageKey mid : extraIds) {
		if (!sorted.contains(mid)) {
			if (const auto item = _session->data().message(PeerId(chat.peerId), MsgId(mid))) {
				sorted.insert(mid, item);
			}
		}
	}
	out.reserve(sorted.size());
	for (auto it = sorted.constBegin(); it != sorted.constEnd(); ++it) {
		out.append(buildMessageItem(it.value()));
	}
	return out;
}

void AyuGramBackend::setSelfStatus(OnlineStatus status) {
	_localStatus = status;
	const bool enableGhost = (status == OnlineStatus::Invisible)
		|| (status == OnlineStatus::InvisibleForAll);
	if (_session) {
		auto &ghost = AyuSettings::ghost(_session);
		if (ghost.isGhostModeActive() != enableGhost) {
			ghost.setGhostModeEnabled(enableGhost);
			AyuSettings::save();
		}
	}
	Q_EMIT selfStatusChanged(_localStatus, ghostModeActive());
}

void AyuGramBackend::setChatArchived(PeerKey peerId, bool archived) {
	if (!_session || peerId == 0) return;
	const auto history = _session->data().history(PeerId(peerId));
	if (history->peer->isSelf()) return;
	_session->api().toggleHistoryArchived(history, archived, [=] {
		scheduleContactsRefresh();
		Q_EMIT contactUpdated(peerId);
	});
}

void AyuGramBackend::setChatMuted(PeerKey peerId, bool muted) {
	if (!_session || peerId == 0) return;
	const auto peer = _session->data().peer(PeerId(peerId));
	const Data::MuteValue val = muted
		? Data::MuteValue{ .forever = true }
		: Data::MuteValue{ .unmute = true };
	_session->data().notifySettings().update(peer, val);
	Q_EMIT contactUpdated(peerId);
	scheduleContactsRefresh();
}

namespace {

TextWithTags parseMarkdownToTextWithTags(const QString &text) {
	const auto parsed = MessageRenderer::parseMarkdown(text);
	EntitiesInText tgEntities;
	tgEntities.reserve(parsed.entities.size());
	for (const auto &ent : parsed.entities) {
		EntityType type = EntityType::Invalid;
		QString data = ent.data;
		switch (ent.kind) {
		case TextEntityKind::Bold: type = EntityType::Bold; break;
		case TextEntityKind::Italic: type = EntityType::Italic; break;
		case TextEntityKind::Underline: type = EntityType::Underline; break;
		case TextEntityKind::StrikeOut: type = EntityType::StrikeOut; break;
		case TextEntityKind::Code: type = EntityType::Code; break;
		case TextEntityKind::Pre:
			type = EntityType::Pre;
			if (data.compare(QStringLiteral("c#"), Qt::CaseInsensitive) == 0) {
				data = QStringLiteral("csharp");
			}
			break;
		case TextEntityKind::Blockquote: type = EntityType::Blockquote; break;
		case TextEntityKind::Spoiler: type = EntityType::Spoiler; break;
		case TextEntityKind::CustomUrl: type = EntityType::CustomUrl; break;
		case TextEntityKind::Url: continue; // auto-detected by PrepareForSending
		}
		if (type != EntityType::Invalid && ent.length > 0) {
			tgEntities.push_back(EntityInText(type, ent.offset, ent.length, data));
		}
	}
	return TextWithTags{
		parsed.text,
		TextUtilities::ConvertEntitiesToTextTags(tgEntities)
	};
}

} // namespace

void AyuGramBackend::sendMessage(const ChatKey &chat, const QString &text, const ReplyQuote &reply) {
	if (!_session || !chat.isValid() || text.trimmed().isEmpty()) {
		return;
	}
	const auto history = _session->data().history(PeerId(chat.peerId));
	auto action = Api::SendAction(history);
	if (chat.isTopic()) {
		action.replyTo.topicRootId = MsgId(chat.topicRootId);
		action.replyTo.messageId = FullMsgId(PeerId(chat.peerId), MsgId(chat.topicRootId));
	}
	if (reply.isValid()) {
		action.replyTo.messageId = FullMsgId(PeerId(chat.peerId), MsgId(reply.replyToMsgId));
		const QString trimmedQuote = reply.quoteText.trimmed();
		if (!trimmedQuote.isEmpty()) {
			action.replyTo.quote = TextWithEntities{ trimmedQuote };
			action.replyTo.quoteOffset = qMax(0, reply.quoteOffset);
		}
	}
	auto msg = Api::MessageToSend(action);
	msg.textWithTags = parseMarkdownToTextWithTags(text);
	_session->api().sendMessage(std::move(msg));
	scheduleChatRefresh(chat);
	Q_EMIT outgoingMessageSent(chat.peerId);
}

void AyuGramBackend::sendAttachment(const ChatKey &chat, const QStringList &filePaths, bool asPhoto) {
	QVector<PendingAttachment> items;
	items.reserve(filePaths.size());
	for (const QString &p : filePaths) {
		PendingAttachment att;
		att.filePath = p;
		att.displayName = QFileInfo(p).fileName();
		items.append(std::move(att));
	}
	sendAttachments(chat, items, QString(), asPhoto, {});
}

void AyuGramBackend::sendAttachments(
		const ChatKey &chat,
		const QVector<PendingAttachment> &attachments,
		const QString &caption,
		bool compressMedia,
		const ReplyQuote &reply) {
	if (!_session || !chat.isValid() || attachments.isEmpty()) {
		return;
	}
	const bool isPremium = _session->user()->isPremium();
	Ui::PreparedList combined;

	for (const auto &att : attachments) {
		if (!att.filePath.isEmpty()) {
			auto part = Storage::PrepareMediaList(QStringList{ att.filePath }, 320, isPremium);
			if (!part.files.empty()) {
				combined.mergeToEnd(std::move(part));
			}
		} else if (!att.pastedImage.isNull()) {
			QImage imgCopy = att.pastedImage;
			QByteArray bytesCopy = att.pastedBytes;
			auto part = Storage::PrepareMediaFromImage(std::move(imgCopy), std::move(bytesCopy), 320);
			if (!part.files.empty()) {
				if (!att.displayName.isEmpty()) {
					part.files.front().displayName = att.displayName;
				}
				combined.mergeToEnd(std::move(part));
			}
		}
	}
	if (combined.files.empty()) {
		return;
	}

	const auto history = _session->data().history(PeerId(chat.peerId));
	auto action = Api::SendAction(history);
	if (chat.isTopic()) {
		action.replyTo.topicRootId = MsgId(chat.topicRootId);
		action.replyTo.messageId = FullMsgId(PeerId(chat.peerId), MsgId(chat.topicRootId));
	}
	if (reply.isValid()) {
		action.replyTo.messageId = FullMsgId(PeerId(chat.peerId), MsgId(reply.replyToMsgId));
		const QString trimmedQuote = reply.quoteText.trimmed();
		if (!trimmedQuote.isEmpty()) {
			action.replyTo.quote = TextWithEntities{ trimmedQuote };
			action.replyTo.quoteOffset = qMax(0, reply.quoteOffset);
		}
	}

	const QString trimmedCaption = caption.trimmed();
	TextWithTags captionTags = trimmedCaption.isEmpty()
		? TextWithTags{}
		: parseMarkdownToTextWithTags(trimmedCaption);

	Ui::SendFilesWay way;
	way.setGroupFiles(true);
	way.setSendImagesAsPhotos(compressMedia);
	auto groups = Ui::DivideByGroups(std::move(combined), way, false);
	const auto mediaType = compressMedia ? SendMediaType::Photo : SendMediaType::File;

	bool captionApplied = false;
	for (auto &group : groups) {
		if (group.list.files.empty()) {
			continue;
		}
		if (!captionApplied && !captionTags.text.isEmpty()) {
			auto &target = (group.type == Ui::AlbumType::File || group.type == Ui::AlbumType::Music)
				? group.list.files.back()
				: group.list.files.front();
			target.caption = std::move(captionTags);
			captionApplied = true;
		}
		const auto album = (group.type != Ui::AlbumType::None && group.list.files.size() > 1)
			? std::make_shared<SendingAlbum>()
			: nullptr;
		_session->api().sendFiles(
			std::move(group.list),
			mediaType,
			album,
			action);
		// Only attach the reply header to the first group if multiple groups are sent
		action.replyTo = FullReplyTo();
		if (chat.isTopic()) {
			action.replyTo.topicRootId = MsgId(chat.topicRootId);
			action.replyTo.messageId = FullMsgId(PeerId(chat.peerId), MsgId(chat.topicRootId));
		}
	}

	scheduleChatRefresh(chat);
	Q_EMIT outgoingMessageSent(chat.peerId);
}

void AyuGramBackend::markChatRead(const ChatKey &chat) {
	if (!_session || !chat.isValid()) {
		return;
	}
	const bool suppressServerRead = !AyuSettings::ghost(_session).sendReadMessages();
	if (chat.isTopic()) {
		if (const auto peer = _session->data().peerLoaded(PeerId(chat.peerId))) {
			if (const auto forum = peer->forum()) {
				if (const auto topic = forum->topicFor(MsgId(chat.topicRootId))) {
					// ForumTopic::readTillEnd() updates local unreadCount immediately and
					// skips MTPmessages_ReadDiscussion when !ghost.sendReadMessages().
					const int prevUnread = topic->replies() ? topic->replies()->displayedUnreadCount() : 0;
					topic->readTillEnd();
					if (prevUnread > 0) {
						Q_EMIT topicsChanged(chat.peerId);
						scheduleContactUpdate(chat.peerId);
						scheduleContactsRefresh();
					}
					return;
				}
			}
		}
	}
	if (const auto history = _session->data().historyLoaded(PeerId(chat.peerId))) {
		const int prevUnread = history->unreadCount();
		// Histories::readInbox() updates local unread state immediately and suppresses
		// MTPmessages_ReadHistory in Histories::sendReadRequests() when !ghost.sendReadMessages().
		_session->data().histories().readInbox(history);
		if (suppressServerRead && history->unreadCount() > 0) {
			history->setUnreadCount(0);
			history->updateChatListEntry();
		}
		if (prevUnread > 0 || history->unreadCount() != prevUnread) {
			scheduleContactUpdate(chat.peerId);
			scheduleContactsRefresh();
		}
	}
}

void AyuGramBackend::openNativeSettings() {
	if (_nativeSettingsHandler) {
		_nativeSettingsHandler();
	}
}

void AyuGramBackend::openMedia(const ChatKey &chat, MessageKey msgId) {
	if (!_session || !chat.isValid() || msgId == 0) {
		return;
	}
	const auto item = _session->data().message(PeerId(chat.peerId), MsgId(msgId));
	if (!item) {
		return;
	}
	const auto media = item->media();
	if (!media) {
		return;
	}
	const auto wnd = Core::App().activePrimaryWindow();
	const auto controller = wnd ? wnd->sessionController() : nullptr;

	if (const auto photo = media->photo()) {
		if (wnd) {
			wnd->openInMediaView(Media::View::OpenRequest(
				controller,
				photo,
				item,
				item->topicRootId(),
				item->sublistPeerId()));
		}
		return;
	}

	if (const auto doc = media->document()) {
		if (doc->isVoiceMessage()) {
			toggleVoicePlayback(chat, msgId);
			return;
		}
		if (wnd && (doc->isVideoFile() || doc->isAnimation() || doc->isVideoMessage() || doc->isImage())) {
			wnd->openInMediaView(Media::View::OpenRequest(
				controller,
				doc,
				item,
				item->topicRootId(),
				item->sublistPeerId()));
			return;
		}
		if (const auto path = doc->filepath(true); !path.isEmpty()) {
			File::Launch(path);
		} else if (controller) {
			Data::ResolveDocument(
				controller,
				doc,
				item,
				item->topicRootId(),
				item->sublistPeerId(),
				false);
		} else {
			doc->save(item->fullId(), QString());
		}
	}
}

void AyuGramBackend::toggleVoicePlayback(const ChatKey &chat, MessageKey msgId) {
	if (!_session || !chat.isValid() || msgId == 0) {
		return;
	}
	const auto item = _session->data().message(PeerId(chat.peerId), MsgId(msgId));
	if (!item || !item->media()) {
		return;
	}
	const auto doc = item->media()->document();
	if (!doc || (!doc->isVoiceMessage() && !doc->isAudioFile())) {
		return;
	}
	Media::Player::instance()->playPause(AudioMsgId(doc, item->fullId()));
}

QString AyuGramBackend::mediaLocalFilePath(const ChatKey &chat, MessageKey msgId) const {
	if (!_session || !chat.isValid() || msgId == 0) {
		return QString();
	}
	const auto savedIt = _savedMediaPaths.constFind(qMakePair(chat.peerId, msgId));
	if (savedIt != _savedMediaPaths.constEnd() && QFileInfo::exists(savedIt.value())) {
		return savedIt.value();
	}
	const auto item = _session->data().message(PeerId(chat.peerId), MsgId(msgId));
	if (!item || !item->media()) {
		return QString();
	}
	if (const auto doc = item->media()->document()) {
		const QString path = doc->filepath(true);
		if (!path.isEmpty() && QFileInfo::exists(path)) {
			return path;
		}
	}
	return QString();
}

QString AyuGramBackend::suggestedMediaFileName(const ChatKey &chat, MessageKey msgId) const {
	if (!_session || !chat.isValid() || msgId == 0) {
		return QStringLiteral("media_%1").arg(msgId);
	}
	const auto item = _session->data().message(PeerId(chat.peerId), MsgId(msgId));
	if (!item || !item->media()) {
		return QStringLiteral("media_%1").arg(msgId);
	}
	if (item->media()->photo()) {
		return QStringLiteral("photo_%1.jpg").arg(msgId);
	}
	if (const auto doc = item->media()->document()) {
		if (!doc->filename().isEmpty()) {
			return doc->filename();
		}
		if (doc->isVoiceMessage()) {
			return QStringLiteral("voice_%1.ogg").arg(msgId);
		}
		if (doc->isVideoMessage() || doc->isVideoFile() || doc->isAnimation()) {
			return QStringLiteral("video_%1.mp4").arg(msgId);
		}
		if (doc->sticker()) {
			return QStringLiteral("sticker_%1.webp").arg(msgId);
		}
	}
	return QStringLiteral("file_%1").arg(msgId);
}

void AyuGramBackend::saveMediaToFile(const ChatKey &chat, MessageKey msgId, const QString &destPath) {
	if (!_session || !chat.isValid() || msgId == 0 || destPath.isEmpty()) {
		return;
	}
	const auto item = _session->data().message(PeerId(chat.peerId), MsgId(msgId));
	if (!item || !item->media()) {
		return;
	}
	if (const auto photo = item->media()->photo()) {
		if (_photoViews.size() >= kMaxMediaViewsCached) {
			_photoViews.clear();
		}
		auto &view = _photoViews[photo->id];
		if (!view) {
			view = photo->createMediaView();
		}
		if (view->image(Data::PhotoSize::Large)) {
			if (view->saveToFile(destPath)) {
				_savedMediaPaths.insert(qMakePair(chat.peerId, msgId), destPath);
			}
		} else {
			_pendingPhotoSaves.append(PendingPhotoSave{
				photo->id,
				chat.peerId,
				msgId,
				destPath,
			});
			view->wanted(Data::PhotoSize::Large, item->fullId());
		}
		return;
	}
	if (const auto doc = item->media()->document()) {
		const QString existing = doc->filepath(true);
		if (!existing.isEmpty() && QFileInfo::exists(existing)) {
			if (QFileInfo(existing) != QFileInfo(destPath)) {
				QFile::remove(destPath);
				if (QFile::copy(existing, destPath)) {
					_savedMediaPaths.insert(qMakePair(chat.peerId, msgId), destPath);
				}
			} else {
				_savedMediaPaths.insert(qMakePair(chat.peerId, msgId), destPath);
			}
			return;
		}
		_savedMediaPaths.insert(qMakePair(chat.peerId, msgId), destPath);
		doc->save(item->fullId(), destPath);
	}
}

void AyuGramBackend::showMediaInFolder(const ChatKey &chat, MessageKey msgId) {
	const QString path = mediaLocalFilePath(chat, msgId);
	if (!path.isEmpty()) {
		File::ShowInFolder(path);
	}
}

void AyuGramBackend::loadMessagesAround(const ChatKey &chat, MessageKey targetMsgId) {
	if (!_session || !chat.isValid() || targetMsgId <= 0) {
		return;
	}
	const auto peer = _session->data().peer(PeerId(chat.peerId));
	const auto weakSession = base::make_weak(_session);

	if (chat.isTopic()) {
		_session->api().request(MTPmessages_GetReplies(
			peer->input(),
			MTP_int(chat.topicRootId),
			MTP_int(targetMsgId),
			MTP_int(0),
			MTP_int(-15),
			MTP_int(30),
			MTP_int(0),
			MTP_int(0),
			MTP_long(0)
		)).done([=](const MTPmessages_Messages &result) {
			const auto s = weakSession.get();
			if (!s) return;
			auto &ids = _topicMsgIds[chat];
			const auto process = [&](const MTPVector<MTPMessage> &msgs,
				const MTPVector<MTPChat> &chats,
				const MTPVector<MTPUser> &users) {
				s->data().processUsers(users);
				s->data().processChats(chats);
				for (const auto &m : msgs.v) {
					if (const auto item = s->data().addNewMessage(m, MessageFlags(), NewMessageType::Existing)) {
						if (!ids.contains(item->id.bare)) {
							ids.append(item->id.bare);
						}
					}
				}
			};
			result.match([&](const MTPDmessages_messages &d) {
				process(d.vmessages(), d.vchats(), d.vusers());
			}, [&](const MTPDmessages_messagesSlice &d) {
				process(d.vmessages(), d.vchats(), d.vusers());
			}, [&](const MTPDmessages_channelMessages &d) {
				process(d.vmessages(), d.vchats(), d.vusers());
			}, [](const MTPDmessages_messagesNotModified &) {
			});
			std::sort(ids.begin(), ids.end());
			scheduleChatRefresh(chat);
		}).send();
		return;
	}

	_session->api().request(MTPmessages_GetHistory(
		peer->input(),
		MTP_int(targetMsgId),
		MTP_int(0),
		MTP_int(-15),
		MTP_int(30),
		MTP_int(0),
		MTP_int(0),
		MTP_long(0)
	)).done([=](const MTPmessages_Messages &result) {
		const auto s = weakSession.get();
		if (!s) return;
		auto &extra = _extraLoadedMsgIds[chat];
		const auto process = [&](const MTPVector<MTPMessage> &msgs,
			const MTPVector<MTPChat> &chats,
			const MTPVector<MTPUser> &users) {
			s->data().processUsers(users);
			s->data().processChats(chats);
			for (const auto &m : msgs.v) {
				if (const auto item = s->data().addNewMessage(m, MessageFlags(), NewMessageType::Existing)) {
					if (!extra.contains(item->id.bare)) {
						extra.append(item->id.bare);
					}
				}
			}
		};
		result.match([&](const MTPDmessages_messages &d) {
			process(d.vmessages(), d.vchats(), d.vusers());
		}, [&](const MTPDmessages_messagesSlice &d) {
			process(d.vmessages(), d.vchats(), d.vusers());
		}, [&](const MTPDmessages_channelMessages &d) {
			process(d.vmessages(), d.vchats(), d.vusers());
		}, [](const MTPDmessages_messagesNotModified &) {
		});
		scheduleChatRefresh(chat);
	}).send();
}

bool AyuGramBackend::hasMoreOlderMessages(const ChatKey &chat) const {
	if (!_session || !chat.isValid()) return false;
	return !_reachedStartChats.contains(chat);
}

bool AyuGramBackend::isLoadingOlderMessages(const ChatKey &chat) const {
	return _loadingOlderChats.contains(chat);
}

void AyuGramBackend::loadOlderMessages(const ChatKey &chat) {
	if (!_session || !chat.isValid()
		|| _loadingOlderChats.contains(chat)
		|| _reachedStartChats.contains(chat)) {
		return;
	}

	if (chat.isTopic()) {
		const auto ids = _topicMsgIds.value(chat);
		MessageKey oldestId = 0;
		for (MessageKey mid : ids) {
			if (IsServerMsgId(MsgId(mid)) && (oldestId == 0 || mid < oldestId)) {
				oldestId = mid;
			}
		}
		if (oldestId == 0) {
			ensureHistoryLoaded(chat);
			return;
		}
		_loadingOlderChats.insert(chat);
		loadTopicSlice(chat, oldestId, kOlderHistorySlice, true);
		return;
	}

	const auto history = _session->data().historyLoaded(PeerId(chat.peerId));
	if (!history) {
		return;
	}

	MsgId oldestId = 0;
	for (const auto &block : history->blocks) {
		for (const auto &elem : block->messages) {
			const auto mid = elem->data()->id;
			if (IsServerMsgId(mid) && (oldestId == 0 || mid < oldestId)) {
				oldestId = mid;
			}
		}
	}
	if (oldestId == 0) {
		ensureHistoryLoaded(chat);
		return;
	}

	_loadingOlderChats.insert(chat);

	const auto weakSession = base::make_weak(_session);
	_session->api().request(MTPmessages_GetHistory(
		history->peer->input(),
		MTP_int(oldestId),
		MTP_int(0),
		MTP_int(0),
		MTP_int(kOlderHistorySlice),
		MTP_int(0),
		MTP_int(0),
		MTP_long(0)
	)).done([=](const MTPmessages_Messages &result) {
		_loadingOlderChats.remove(chat);
		const auto s = weakSession.get();
		if (!s) return;

		bool emptyOrComplete = false;
		const auto process = [&](const MTPVector<MTPMessage> &msgs,
			const MTPVector<MTPChat> &chats,
			const MTPVector<MTPUser> &users,
			bool isFullList) {
			s->data().processUsers(users);
			s->data().processChats(chats);
			if (isFullList || msgs.v.isEmpty()) {
				emptyOrComplete = true;
			}
			history->addOlderSlice(msgs.v);
		};
		result.match([&](const MTPDmessages_messages &data) {
			process(data.vmessages(), data.vchats(), data.vusers(), true);
		}, [&](const MTPDmessages_messagesSlice &data) {
			process(data.vmessages(), data.vchats(), data.vusers(), false);
		}, [&](const MTPDmessages_channelMessages &data) {
			process(data.vmessages(), data.vchats(), data.vusers(), false);
		}, [&](const MTPDmessages_messagesNotModified &) {
			emptyOrComplete = true;
		});

		MsgId newOldest = 0;
		for (const auto &block : history->blocks) {
			for (const auto &elem : block->messages) {
				const auto mid = elem->data()->id;
				if (IsServerMsgId(mid) && (newOldest == 0 || mid < newOldest)) {
					newOldest = mid;
				}
			}
		}
		if (emptyOrComplete || newOldest == 0 || newOldest >= oldestId) {
			_reachedStartChats.insert(chat);
		}
		scheduleChatRefresh(chat);
	}).fail([=](const MTP::Error &) {
		_loadingOlderChats.remove(chat);
		scheduleChatRefresh(chat);
	}).send();
}

int AyuGramBackend::requestHistorySlice(PeerKey peerId, MessageKey offsetMsgId, int limit) {
	if (!_session || peerId == 0) {
		return 0;
	}
	const int reqId = _nextHistoryRequestId++;
	const auto peer = _session->data().peer(PeerId(peerId));
	const auto weakSession = base::make_weak(_session);
	const int safeLimit = qBound(10, limit, 100);

	_session->api().request(MTPmessages_GetHistory(
		peer->input(),
		MTP_int(offsetMsgId),
		MTP_int(0),
		MTP_int(0),
		MTP_int(safeLimit),
		MTP_int(0),
		MTP_int(0),
		MTP_long(0)
	)).done([=](const MTPmessages_Messages &result) {
		const auto s = weakSession.get();
		if (!s) return;

		QMap<MessageKey, MessageItem> byId;
		bool isFull = false;
		int receivedCount = 0;

		const auto process = [&](const MTPVector<MTPMessage> &msgs,
			const MTPVector<MTPChat> &chats,
			const MTPVector<MTPUser> &users,
			bool full) {
			s->data().processUsers(users);
			s->data().processChats(chats);
			isFull = full;
			receivedCount = msgs.v.size();
			for (const auto &m : msgs.v) {
				if (const auto item = s->data().addNewMessage(m, MessageFlags(), NewMessageType::Existing)) {
					byId.insert(item->id.bare, buildMessageItem(item));
				}
			}
		};

		result.match([&](const MTPDmessages_messages &data) {
			process(data.vmessages(), data.vchats(), data.vusers(), true);
		}, [&](const MTPDmessages_messagesSlice &data) {
			process(data.vmessages(), data.vchats(), data.vusers(), false);
		}, [&](const MTPDmessages_channelMessages &data) {
			process(data.vmessages(), data.vchats(), data.vusers(), false);
		}, [&](const MTPDmessages_messagesNotModified &) {
			isFull = true;
		});

		// Include AyuGram-deleted messages cached locally in the same ID window
		if (const auto history = s->data().historyLoaded(PeerId(peerId))) {
			const MessageKey minId = byId.isEmpty() ? 0 : byId.firstKey();
			const MessageKey maxId = (offsetMsgId == 0) ? 0 : offsetMsgId;
			for (const auto &block : history->blocks) {
				for (const auto &elem : block->messages) {
					const auto item = elem->data();
					if (!item->isDeleted()) continue;
					const MessageKey mid = item->id.bare;
					if (byId.contains(mid)) continue;
					if (minId > 0 && mid < minId && !isFull) continue;
					if (maxId > 0 && mid >= maxId) continue;
					byId.insert(mid, buildMessageItem(item));
				}
			}
		}

		QVector<MessageItem> out;
		out.reserve(byId.size());
		for (auto it = byId.constBegin(); it != byId.constEnd(); ++it) {
			out.append(it.value());
		}
		const bool hasMore = !isFull && receivedCount > 0;
		Q_EMIT historySliceLoaded(reqId, peerId, out, hasMore);
	}).fail([=](const MTP::Error &) {
		Q_EMIT historySliceLoaded(reqId, peerId, {}, false);
	}).send();

	return reqId;
}

int AyuGramBackend::requestHistoryAround(PeerKey peerId, MessageKey targetMsgId, int limit) {
	if (!_session || peerId == 0 || targetMsgId <= 0) {
		return 0;
	}
	const int reqId = _nextHistoryRequestId++;
	const auto peer = _session->data().peer(PeerId(peerId));
	const auto weakSession = base::make_weak(_session);
	const int safeLimit = qBound(10, limit, 100);
	const int half = safeLimit / 2;

	_session->api().request(MTPmessages_GetHistory(
		peer->input(),
		MTP_int(targetMsgId),
		MTP_int(0),
		MTP_int(-half),
		MTP_int(safeLimit),
		MTP_int(0),
		MTP_int(0),
		MTP_long(0)
	)).done([=](const MTPmessages_Messages &result) {
		const auto s = weakSession.get();
		if (!s) return;

		QMap<MessageKey, MessageItem> byId;
		bool isFull = false;
		int receivedCount = 0;

		const auto process = [&](const MTPVector<MTPMessage> &msgs,
			const MTPVector<MTPChat> &chats,
			const MTPVector<MTPUser> &users,
			bool full) {
			s->data().processUsers(users);
			s->data().processChats(chats);
			isFull = full;
			receivedCount = msgs.v.size();
			for (const auto &m : msgs.v) {
				if (const auto item = s->data().addNewMessage(m, MessageFlags(), NewMessageType::Existing)) {
					byId.insert(item->id.bare, buildMessageItem(item));
				}
			}
		};

		result.match([&](const MTPDmessages_messages &data) {
			process(data.vmessages(), data.vchats(), data.vusers(), true);
		}, [&](const MTPDmessages_messagesSlice &data) {
			process(data.vmessages(), data.vchats(), data.vusers(), false);
		}, [&](const MTPDmessages_channelMessages &data) {
			process(data.vmessages(), data.vchats(), data.vusers(), false);
		}, [&](const MTPDmessages_messagesNotModified &) {
			isFull = true;
		});

		// Ensure local AyuGram-deleted target or neighbors in this window are included
		if (const auto history = s->data().historyLoaded(PeerId(peerId))) {
			const MessageKey minId = byId.isEmpty() ? targetMsgId : byId.firstKey();
			const MessageKey maxId = byId.isEmpty() ? targetMsgId : byId.lastKey();
			for (const auto &block : history->blocks) {
				for (const auto &elem : block->messages) {
					const auto item = elem->data();
					const MessageKey mid = item->id.bare;
					if (mid == targetMsgId || (item->isDeleted() && mid >= minId && mid <= maxId)) {
						if (!byId.contains(mid)) {
							byId.insert(mid, buildMessageItem(item));
						}
					}
				}
			}
		}

		QVector<MessageItem> out;
		out.reserve(byId.size());
		for (auto it = byId.constBegin(); it != byId.constEnd(); ++it) {
			out.append(it.value());
		}
		const bool hasOlder = !isFull && receivedCount > 0;
		const bool hasNewer = !isFull && !out.isEmpty();
		Q_EMIT historyAroundLoaded(reqId, peerId, targetMsgId, out, hasOlder, hasNewer);
	}).fail([=](const MTP::Error &) {
		Q_EMIT historyAroundLoaded(reqId, peerId, targetMsgId, {}, false, false);
	}).send();

	return reqId;
}

int AyuGramBackend::requestPeerSearch(PeerKey peerId, const QString &query, MessageKey offsetMsgId, int limit) {
	const QString trimmed = query.trimmed();
	if (!_session || peerId == 0 || trimmed.isEmpty()) {
		return 0;
	}
	const int reqId = _nextHistoryRequestId++;
	const auto peer = _session->data().peer(PeerId(peerId));
	const auto weakSession = base::make_weak(_session);
	const int safeLimit = qBound(10, limit, 100);

	_session->api().request(MTPmessages_Search(
		MTP_flags(0),
		peer->input(),
		MTP_string(trimmed),
		MTP_inputPeerEmpty(),      // from_id
		MTPInputPeer(),            // saved_peer_id
		MTPVector<MTPReaction>(),  // saved_reaction
		MTP_int(0),                // top_msg_id
		MTP_inputMessagesFilterEmpty(),
		MTP_int(0),                // min_date
		MTP_int(0),                // max_date
		MTP_int(offsetMsgId),      // offset_id
		MTP_int(0),                // add_offset
		MTP_int(safeLimit),        // limit
		MTP_int(0),                // max_id
		MTP_int(0),                // min_id
		MTP_long(0)                // hash
	)).done([=](const MTPmessages_Messages &result) {
		const auto s = weakSession.get();
		if (!s) return;

		QVector<MessageItem> matches;
		QSet<MessageKey> seenIds;
		int totalCount = 0;
		bool isFull = false;
		int receivedCount = 0;

		const auto process = [&](const MTPVector<MTPMessage> &msgs,
			const MTPVector<MTPChat> &chats,
			const MTPVector<MTPUser> &users,
			int count,
			bool full) {
			s->data().processUsers(users);
			s->data().processChats(chats);
			totalCount = count;
			isFull = full;
			receivedCount = msgs.v.size();
			matches.reserve(msgs.v.size());
			for (const auto &m : msgs.v) {
				if (const auto item = s->data().addNewMessage(m, MessageFlags(), NewMessageType::Existing)) {
					const MessageKey mid = item->id.bare;
					if (!seenIds.contains(mid)) {
						seenIds.insert(mid);
						matches.append(buildMessageItem(item));
					}
				}
			}
		};

		result.match([&](const MTPDmessages_messages &data) {
			process(data.vmessages(), data.vchats(), data.vusers(), data.vmessages().v.size(), true);
		}, [&](const MTPDmessages_messagesSlice &data) {
			process(data.vmessages(), data.vchats(), data.vusers(), data.vcount().v, false);
		}, [&](const MTPDmessages_channelMessages &data) {
			process(data.vmessages(), data.vchats(), data.vusers(), data.vcount().v, false);
		}, [&](const MTPDmessages_messagesNotModified &) {
			isFull = true;
		});

		// On first page, also merge any locally retained AyuGram-deleted messages matching query
		if (offsetMsgId == 0) {
			if (const auto history = s->data().historyLoaded(PeerId(peerId))) {
				for (const auto &block : history->blocks) {
					for (const auto &elem : block->messages) {
						const auto item = elem->data();
						if (!item->isDeleted()) continue;
						const MessageKey mid = item->id.bare;
						if (seenIds.contains(mid)) continue;
						const QString txt = item->originalText().text;
						if (txt.contains(trimmed, Qt::CaseInsensitive)) {
							seenIds.insert(mid);
							matches.append(buildMessageItem(item));
							++totalCount;
						}
					}
				}
			}
		}

		// Keep matches sorted newest -> oldest (standard Telegram search order)
		std::sort(matches.begin(), matches.end(), [](const MessageItem &a, const MessageItem &b) {
			return a.id > b.id;
		});
		if (totalCount < matches.size()) {
			totalCount = matches.size();
		}
		const bool hasMore = !isFull && receivedCount > 0;
		Q_EMIT peerSearchResultsReady(reqId, peerId, trimmed, totalCount, matches, hasMore);
	}).fail([=](const MTP::Error &) {
		Q_EMIT peerSearchResultsReady(reqId, peerId, trimmed, 0, {}, false);
	}).send();

	return reqId;
}

void AyuGramBackend::requestFullPeerInfo(PeerKey peerId) {
	if (!_session || peerId == 0) return;
	const auto peer = _session->data().peer(PeerId(peerId));
	_session->api().requestFullPeer(peer);
}

void AyuGramBackend::requestSharedMedia(PeerKey peerId, SharedMediaCategory category) {
	if (!_session || peerId == 0) return;
	const auto peer = _session->data().peer(PeerId(peerId));
	const auto weakSession = base::make_weak(_session);

	_session->api().request(MTPmessages_Search(
		MTP_flags(0),
		peer->input(),
		MTP_string(),
		MTP_inputPeerEmpty(),
		MTPInputPeer(),
		MTPVector<MTPReaction>(),
		MTP_int(0),
		filterForCategory(category),
		MTP_int(0),
		MTP_int(0),
		MTP_int(0),
		MTP_int(0),
		MTP_int(40),
		MTP_int(0),
		MTP_int(0),
		MTP_long(0)
	)).done([=](const MTPmessages_Messages &result) {
		const auto s = weakSession.get();
		if (!s) return;
		QVector<MessageItem> items;
		const auto process = [&](const MTPVector<MTPMessage> &msgs,
			const MTPVector<MTPChat> &chats,
			const MTPVector<MTPUser> &users) {
			s->data().processUsers(users);
			s->data().processChats(chats);
			for (const auto &m : msgs.v) {
				if (const auto item = s->data().addNewMessage(m, MessageFlags(), NewMessageType::Existing)) {
					items.append(buildMessageItem(item));
				}
			}
		};
		result.match([&](const MTPDmessages_messages &d) {
			process(d.vmessages(), d.vchats(), d.vusers());
		}, [&](const MTPDmessages_messagesSlice &d) {
			process(d.vmessages(), d.vchats(), d.vusers());
		}, [&](const MTPDmessages_channelMessages &d) {
			process(d.vmessages(), d.vchats(), d.vusers());
		}, [](const MTPDmessages_messagesNotModified &) {
		});
		Q_EMIT sharedMediaLoaded(peerId, category, items);
	}).fail([=](const MTP::Error &) {
		Q_EMIT sharedMediaLoaded(peerId, category, {});
	}).send();
}

void AyuGramBackend::requestGroupMembers(PeerKey peerId) {
	if (!_session || peerId == 0) return;
	const auto peer = _session->data().peer(PeerId(peerId));
	const auto weakSession = base::make_weak(_session);

	if (const auto channel = peer->asChannel()) {
		_session->api().request(MTPchannels_GetParticipants(
			channel->inputChannel(),
			MTP_channelParticipantsRecent(),
			MTP_int(0),
			MTP_int(100),
			MTP_long(0)
		)).done([=](const MTPchannels_ChannelParticipants &result) {
			const auto s = weakSession.get();
			if (!s) return;
			QVector<PeerMemberItem> out;
			result.match([&](const MTPDchannels_channelParticipants &data) {
				s->data().processUsers(data.vusers());
				s->data().processChats(data.vchats());
				const auto now = base::unixtime::now();
				for (const auto &part : data.vparticipants().v) {
					UserId uid = 0;
					QString role;
					part.match([&](const MTPDchannelParticipant &d) {
						uid = UserId(d.vuser_id());
					}, [&](const MTPDchannelParticipantSelf &d) {
						uid = UserId(d.vuser_id());
					}, [&](const MTPDchannelParticipantCreator &d) {
						uid = UserId(d.vuser_id());
						role = QStringLiteral("Владелец");
					}, [&](const MTPDchannelParticipantAdmin &d) {
						uid = UserId(d.vuser_id());
						role = QStringLiteral("Админ");
					}, [&](const MTPDchannelParticipantBanned &d) {
						const auto mp = peerFromMTP(d.vpeer());
						uid = peerIsUser(mp) ? peerToUser(mp) : UserId(0);
					}, [&](const MTPDchannelParticipantLeft &d) {
						const auto mp = peerFromMTP(d.vpeer());
						uid = peerIsUser(mp) ? peerToUser(mp) : UserId(0);
					});
					if (!uid) continue;
					if (const auto u = s->data().userLoaded(uid)) {
						PeerMemberItem m;
						m.peerId = static_cast<PeerKey>(u->id.value);
						m.displayName = u->name();
						if (!u->username().isEmpty()) {
							m.username = QStringLiteral("@%1").arg(u->username());
						}
						m.roleLabel = role;
						if (u->lastseen().isOnline(now)) {
							m.status = OnlineStatus::Online;
						} else if (u->lastseen().isRecently()) {
							m.status = OnlineStatus::Away;
						} else {
							m.status = OnlineStatus::Offline;
						}
						out.append(m);
					}
				}
			}, [](const MTPDchannels_channelParticipantsNotModified &) {
			});
			Q_EMIT groupMembersLoaded(peerId, out);
		}).fail([=](const MTP::Error &) {
			Q_EMIT groupMembersLoaded(peerId, {});
		}).send();
		return;
	}

	if (const auto chat = peer->asChat()) {
		QVector<PeerMemberItem> out;
		const auto now = base::unixtime::now();
		for (const auto &u : chat->participants) {
			PeerMemberItem m;
			m.peerId = static_cast<PeerKey>(u->id.value);
			m.displayName = u->name();
			if (!u->username().isEmpty()) {
				m.username = QStringLiteral("@%1").arg(u->username());
			}
			if (u->lastseen().isOnline(now)) {
				m.status = OnlineStatus::Online;
			} else if (u->lastseen().isRecently()) {
				m.status = OnlineStatus::Away;
			} else {
				m.status = OnlineStatus::Offline;
			}
			out.append(m);
		}
		Q_EMIT groupMembersLoaded(peerId, out);
		return;
	}

	Q_EMIT groupMembersLoaded(peerId, {});
}

void AyuGramBackend::requestPeerGifts(PeerKey peerId) {
	if (!_session || peerId == 0) return;
	const auto peer = _session->data().peer(PeerId(peerId));
	const auto weakSession = base::make_weak(_session);

	_session->api().request(MTPpayments_GetSavedStarGifts(
		MTP_flags(0),
		peer->input(),
		MTP_int(0),
		MTP_string(),
		MTP_int(50)
	)).done([=](const MTPpayments_SavedStarGifts &result) {
		const auto s = weakSession.get();
		if (!s) return;
		const auto &data = result.data();
		s->data().processUsers(data.vusers());
		s->data().processChats(data.vchats());

		QVector<GiftItem> out;
		for (const auto &rawGift : data.vgifts().v) {
			if (const auto parsed = Api::FromTL(peer, rawGift)) {
				GiftItem g;
				g.id = parsed->info.id;
				g.stars = parsed->info.stars;
				g.date = parsed->date ? QDateTime::fromSecsSinceEpoch(parsed->date) : QDateTime();
				g.messageText = parsed->message.text;
				if (parsed->info.unique) {
					g.isUnique = true;
					g.title = parsed->info.unique->title;
					g.uniqueNumber = parsed->info.unique->number;
				} else {
					g.title = QStringLiteral("Подарок Telegram");
				}
				if (parsed->anonymous) {
					g.senderName = QStringLiteral("Анонимно");
				} else if (parsed->fromId) {
					if (const auto sender = s->data().peerLoaded(parsed->fromId)) {
						g.senderName = sender->name();
					}
				}
				g.thumbnail = resolveDocumentThumbnail(parsed->info.document.get(), FullMsgId(), QSize(48, 48));
				out.append(g);
			}
		}
		Q_EMIT peerGiftsLoaded(peerId, out);
	}).fail([=](const MTP::Error &) {
		Q_EMIT peerGiftsLoaded(peerId, {});
	}).send();
}

void AyuGramBackend::searchGlobalPeers(const QString &query) {
	if (!_session || query.trimmed().isEmpty()) {
		Q_EMIT globalSearchResults(query, {});
		return;
	}
	const auto weakSession = base::make_weak(_session);
	_session->api().request(MTPcontacts_Search(
		MTP_flags(0),
		MTP_string(query),
		MTP_int(30)
	)).done([=](const MTPcontacts_Found &result) {
		const auto s = weakSession.get();
		if (!s) return;
		const auto &data = result.data();
		s->data().processUsers(data.vusers());
		s->data().processChats(data.vchats());

		QVector<ContactItem> out;
		QSet<PeerKey> seen;
		const auto addList = [&](const MTPVector<MTPPeer> &peers) {
			for (const auto &p : peers.v) {
				const auto pid = peerFromMTP(p);
				const PeerKey key = static_cast<PeerKey>(pid.value);
				if (key == 0 || seen.contains(key)) continue;
				seen.insert(key);
				if (const auto peer = s->data().peerLoaded(pid)) {
					out.append(buildPeerContactItem(peer));
				}
			}
		};
		addList(data.vmy_results());
		addList(data.vresults());
		Q_EMIT globalSearchResults(query, out);
	}).fail([=](const MTP::Error &) {
		Q_EMIT globalSearchResults(query, {});
	}).send();
}

} // namespace Gram2k
