#include "nostalgy/bridge/ayugram_backend.h"

#include "api/api_authorizations.h"
#include "api/api_blocked_peers.h"
#include "api/api_cloud_password.h"
#include "api/api_global_privacy.h"
#include "api/api_peer_photo.h"
#include "api/api_self_destruct.h"
#include "api/api_sensitive_content.h"
#include "api/api_user_privacy.h"
#include "apiwrap.h"
#include "ayu/ayu_settings.h"
#include "ayu/data/ayu_database.h"
#include "ayu/features/filters/filters_cache_controller.h"
#include "core/application.h"
#include "core/core_cloud_password.h"
#include "core/core_settings.h"
#include "data/data_auto_download.h"
#include "data/data_chat_filters.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "data/notify/data_notify_settings.h"
#include "lang/lang_instance.h"
#include "main/main_account.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "main/main_session_settings.h"
#include "mtproto/mtproto_proxy_data.h"
#include "platform/platform_specific.h"
#include "storage/cache/storage_cache_database.h"
#include "storage/storage_domain.h"
#include "ui/emoji_config.h"
#include "ui/power_saving.h"
#include "ui/text/format_values.h"
#include "ui/widgets/fields/input_field.h"
#include "webrtc/webrtc_environment.h"

#include <QtCore/QByteArray>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QUuid>
#include <QtGui/QImage>
#include <algorithm>

namespace Nostalgy {
namespace {

PrivacyLevel fromPrivacyOption(Api::UserPrivacy::Option opt) {
	switch (opt) {
	case Api::UserPrivacy::Option::Everyone: return PrivacyLevel::Everyone;
	case Api::UserPrivacy::Option::Contacts:
	case Api::UserPrivacy::Option::CloseFriends: return PrivacyLevel::Contacts;
	case Api::UserPrivacy::Option::Nobody: return PrivacyLevel::Nobody;
	}
	return PrivacyLevel::Everyone;
}

Api::UserPrivacy::Option toPrivacyOption(PrivacyLevel lvl) {
	switch (lvl) {
	case PrivacyLevel::Everyone: return Api::UserPrivacy::Option::Everyone;
	case PrivacyLevel::Contacts: return Api::UserPrivacy::Option::Contacts;
	case PrivacyLevel::Nobody: return Api::UserPrivacy::Option::Nobody;
	}
	return Api::UserPrivacy::Option::Everyone;
}

QString formatByteSizeRu(qint64 bytes) {
	if (bytes <= 0) return QStringLiteral("0 МБ");
	const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
	if (mb >= 1024.0) {
		return QStringLiteral("%1 ГБ").arg(mb / 1024.0, 0, 'f', 2);
	}
	return QStringLiteral("%1 МБ").arg(mb, 0, 'f', 1);
}

int toIntProxyType(MTP::ProxyData::Type t) {
	switch (t) {
	case MTP::ProxyData::Type::Http: return 1;
	case MTP::ProxyData::Type::Mtproto: return 2;
	case MTP::ProxyData::Type::Socks5:
	default: return 0;
	}
}

MTP::ProxyData::Type fromIntProxyType(int t) {
	switch (t) {
	case 1: return MTP::ProxyData::Type::Http;
	case 2: return MTP::ProxyData::Type::Mtproto;
	case 0:
	default: return MTP::ProxyData::Type::Socks5;
	}
}

} // namespace

void AyuGramBackend::setNativeSettingsSectionHandler(std::function<void(const QString &)> handler) {
	_nativeSettingsSectionHandler = std::move(handler);
}

void AyuGramBackend::openNativeSettingsSection(const QString &sectionKey) {
	if (_nativeSettingsSectionHandler) {
		_nativeSettingsSectionHandler(sectionKey);
	} else {
		openNativeSettings();
	}
}

void AyuGramBackend::populateCoreSettings(SettingsSnapshot &out) const {
	auto &cs = Core::App().settings();
	const auto &ayu = AyuSettings::getInstance();

	// ===== Telegram Core: System & Startup =====
	out.autostart = cAutoStart();
	const auto wm = cs.workMode();
	out.tgWorkMode = (wm == Core::Settings::WorkMode::TrayOnly)
		? 1
		: (wm == Core::Settings::WorkMode::WindowOnly ? 2 : 0);
	out.showTrayIcon = (wm != Core::Settings::WorkMode::WindowOnly);
	out.tgHardwareAcceleratedVideo = cs.hardwareAcceleratedVideo();
	out.tgPowerSavingEnabled = PowerSaving::Current() != PowerSaving::Flags(0);
	const QString langName = Lang::GetInstance().nativeName();
	if (!langName.isEmpty()) {
		out.tgLanguageName = langName;
	}

	// ===== Telegram Core: Notifications =====
	out.tgDesktopNotify = cs.desktopNotify();
	out.tgSoundNotify = cs.soundNotify();
	out.tgFlashBounceNotify = cs.flashBounceNotify();
	out.tgNotifyView = static_cast<int>(cs.notifyView());
	out.tgIncludeMutedCounter = cs.includeMutedCounter();
	out.tgIncludeMutedCounterFolders = cs.includeMutedCounterFolders();
	out.tgCountUnreadMessages = cs.countUnreadMessages();
	out.tgNotifyAboutPinned = cs.notifyAboutPinned();
	if (_session) {
		const auto &ns = _session->data().notifySettings();
		out.tgNotifyPrivate = !ns.isMuted(Data::DefaultNotify::User);
		out.tgNotifyGroups = !ns.isMuted(Data::DefaultNotify::Group);
		out.tgNotifyChannels = !ns.isMuted(Data::DefaultNotify::Broadcast);
	}

	// ===== Telegram Core: Chats, Media & Storage =====
	out.tgLargeEmoji = cs.largeEmoji();
	out.tgReplaceEmoji = cs.replaceEmoji();
	out.tgSpellchecker = cs.spellcheckerEnabled();
	out.tgAutoDownloadDictionaries = cs.autoDownloadDictionaries();
	out.tgAskDownloadPath = cs.askDownloadPath();
	out.tgDownloadPath = cs.downloadPath();
	if (_session) {
		const auto &ad = _session->settings().autoDownload();
		using Src = Data::AutoDownload::Source;
		using Tp = Data::AutoDownload::Type;
		out.tgAutoDownloadPhotoPrivate = ad.bytesLimit(Src::User, Tp::Photo) > 0;
		out.tgAutoDownloadPhotoGroups = ad.bytesLimit(Src::Group, Tp::Photo) > 0;
		out.tgAutoDownloadPhotoChannels = ad.bytesLimit(Src::Channel, Tp::Photo) > 0;
		out.tgAutoDownloadFilePrivate = ad.bytesLimit(Src::User, Tp::File) > 0;
		out.tgAutoDownloadFileGroups = ad.bytesLimit(Src::Group, Tp::File) > 0;
		out.tgAutoDownloadFileChannels = ad.bytesLimit(Src::Channel, Tp::File) > 0;
		out.tgAutoPlayGif = ad.bytesLimit(Src::User, Tp::AutoPlayGIF) > 0;
		out.tgAutoPlayVideo = ad.bytesLimit(Src::User, Tp::AutoPlayVideo) > 0;
	}
	out.tgCacheSizeText = _cachedStorageSizeText;

	// ===== Telegram Core: Calls & Audio =====
	out.tgPlaybackDeviceId = cs.callPlaybackDeviceId();
	out.tgCaptureDeviceId = cs.callCaptureDeviceId();
	out.tgCameraDeviceId = cs.cameraDeviceId();
	out.tgCallOutputVolume = cs.callOutputVolume();
	out.tgCallInputVolume = cs.callInputVolume();
	out.tgCallAudioDucking = cs.callAudioDuckingEnabled();

	// ===== Telegram Core: Proxy =====
	const auto &px = cs.proxy();
	switch (px.settings()) {
	case MTP::ProxyData::Settings::Disabled: out.tgProxyMode = 0; break;
	case MTP::ProxyData::Settings::System: out.tgProxyMode = 1; break;
	case MTP::ProxyData::Settings::Enabled: out.tgProxyMode = 2; break;
	}
	out.tgTryIPv6 = px.tryIPv6();
	out.tgUseProxyForCalls = px.useProxyForCalls();
	const auto sel = px.selected();
	if (sel.type != MTP::ProxyData::Type::None) {
		out.proxyType = toIntProxyType(sel.type);
		out.proxyHost = sel.host;
		out.proxyPort = static_cast<int>(sel.port);
		out.proxyUser = sel.user;
		out.proxyPassword = sel.password;
	}

	// ===== AyuGram Preferences =====
	out.useGlobalGhostMode = ayu.useGlobalGhostMode();
	const auto &ghost = _session ? AyuSettings::ghost(_session) : AyuSettings::ghost();
	out.ghostModeActive = ghost.isGhostModeActive();
	out.sendReadMessages = ghost.sendReadMessages();
	out.sendReadStories = ghost.sendReadStories();
	out.sendOnlinePackets = ghost.sendOnlinePackets();
	out.sendUploadProgress = ghost.sendUploadProgress();
	out.sendOfflineAfterOnline = ghost.sendOfflinePacketAfterOnline();
	out.markReadAfterAction = ghost.markReadAfterAction();
	out.useScheduledMessages = ghost.useScheduledMessages();
	out.sendWithoutSoundMode = static_cast<int>(ghost.sendWithoutSound());
	out.suggestGhostBeforeStory = ghost.suggestGhostModeBeforeViewingStory();

	out.saveDeletedMessages = ayu.saveDeletedMessages();
	out.saveMessagesHistory = ayu.saveMessagesHistory();
	out.saveForBots = ayu.saveForBots();
	out.localPremium = ayu.localPremium();
	out.disableAds = ayu.disableAds();

	out.translationProvider = static_cast<int>(ayu.translationProvider());
	out.showPeerIdMode = static_cast<int>(ayu.showPeerId());
	out.disableStories = ayu.disableStories();
	out.disableOpenLinkWarning = ayu.disableOpenLinkWarning();
	out.collapseSimilarChannels = ayu.collapseSimilarChannels();
	out.hideSimilarChannels = ayu.hideSimilarChannels();
	out.disableNotificationsDelay = ayu.disableNotificationsDelay();
	out.filterZalgo = ayu.filterZalgo();
	out.improveLinkPreviews = ayu.improveLinkPreviews();
	out.showSeconds = ayu.showMessageSeconds();
	out.stickerConfirmation = ayu.stickerConfirmation();
	out.gifConfirmation = ayu.gifConfirmation();
	out.voiceConfirmation = ayu.voiceConfirmation();
	out.roundConfirmation = ayu.roundConfirmation();
	out.spoofWebviewAsAndroid = ayu.spoofWebviewAsAndroid();
	out.increaseWebviewHeight = ayu.increaseWebviewHeight();
	out.increaseWebviewWidth = ayu.increaseWebviewWidth();

	out.showOnlyAddedEmojis = ayu.showOnlyAddedEmojisAndStickers();
	out.unlimitedRecentStickers = ayu.unlimitedRecentStickers();
	out.showChannelReactions = ayu.showChannelReactions();
	out.showGroupReactions = ayu.showGroupReactions();
	out.showPrivateReactions = ayu.showPrivateChatReactions();
	out.channelBottomButton = static_cast<int>(ayu.channelBottomButton());
	out.quickAdminShortcuts = ayu.quickAdminShortcuts();
	out.disableGreetingSticker = ayu.disableGreetingSticker();
	out.showMessageShot = ayu.showMessageShot();
	out.replaceBottomInfoWithIcons = ayu.replaceBottomInfoWithIcons();
	out.deletedMark = ayu.deletedMark();
	out.editedMark = ayu.editedMark();
	out.removeMessageTail = ayu.removeMessageTail();
	out.hideFastShare = ayu.hideFastShare();
	out.simpleQuotes = ayu.simpleQuotesAndReplies();
	out.semiTransparentDeleted = ayu.semiTransparentDeletedMessages();
	out.messageBubbleRadius = ayu.messageBubbleRadius();
	out.wideMultiplier = ayu.wideMultiplier();

	out.hideNotificationBadge = ayu.hideNotificationBadge();
	out.hideNotificationCounters = ayu.hideNotificationCounters();
	out.hideAllChatsFolder = ayu.hideAllChatsFolder();
	out.avatarCorners = ayu.avatarCorners();
	out.singleCornerRadius = ayu.singleCornerRadius();
	out.materialSwitches = ayu.materialSwitches();
	out.disableCustomBackgrounds = ayu.disableCustomBackgrounds();
	out.hidePremiumStatuses = ayu.hidePremiumStatuses();
	out.monoFont = ayu.monoFont();
	out.showGhostToggleInTray = ayu.showGhostToggleInTray();
	out.showStreamerToggleInTray = ayu.showStreamerToggleInTray();
	out.streamerMode = ayu.streamerMode();
	out.ctxReactions = static_cast<int>(ayu.showReactionsPanelInContextMenu());
	out.ctxViews = static_cast<int>(ayu.showViewsPanelInContextMenu());
	out.ctxHideMessage = static_cast<int>(ayu.showHideMessageInContextMenu());
	out.ctxUserMessages = static_cast<int>(ayu.showUserMessagesInContextMenu());
	out.ctxMessageDetails = static_cast<int>(ayu.showMessageDetailsInContextMenu());
	out.ctxRepeatMessage = static_cast<int>(ayu.showRepeatMessageInContextMenu());
	out.ctxAddFilter = static_cast<int>(ayu.showAddFilterInContextMenu());

	out.filtersEnabled = ayu.filtersEnabled();
	out.filtersEnabledInChats = ayu.filtersEnabledInChats();
	out.hideFromBlocked = ayu.hideFromBlocked();
	out.crashReporting = ayu.crashReporting();
}

void AyuGramBackend::applyCoreSettings(const SettingsSnapshot &s) {
	auto &cs = Core::App().settings();
	auto &ayu = AyuSettings::getInstance();

	// ===== Telegram Core: System & Startup =====
	if (Platform::AutostartSupported() && cAutoStart() != s.autostart) {
		cSetAutoStart(s.autostart);
		Platform::AutostartToggle(s.autostart);
	}
	const auto newWorkMode = (s.tgWorkMode == 1)
		? Core::Settings::WorkMode::TrayOnly
		: (s.tgWorkMode == 2 ? Core::Settings::WorkMode::WindowOnly : Core::Settings::WorkMode::WindowAndTray);
	if (cs.workMode() != newWorkMode) {
		cs.setWorkMode(newWorkMode);
	}
	cs.setHardwareAcceleratedVideo(s.tgHardwareAcceleratedVideo);
	if (s.tgPowerSavingEnabled != (PowerSaving::Current() != PowerSaving::Flags(0))) {
		PowerSaving::Set(s.tgPowerSavingEnabled ? PowerSaving::kAll : PowerSaving::Flags(0));
	}

	// ===== Telegram Core: Notifications =====
	cs.setDesktopNotify(s.tgDesktopNotify);
	cs.setSoundNotify(s.tgSoundNotify);
	cs.setFlashBounceNotify(s.tgFlashBounceNotify);
	cs.setNotifyView(static_cast<Core::Settings::NotifyView>(qBound(0, s.tgNotifyView, 2)));
	cs.setIncludeMutedCounter(s.tgIncludeMutedCounter);
	cs.setIncludeMutedCounterFolders(s.tgIncludeMutedCounterFolders);
	cs.setCountUnreadMessages(s.tgCountUnreadMessages);
	cs.setNotifyAboutPinned(s.tgNotifyAboutPinned);
	if (_session) {
		auto &ns = _session->data().notifySettings();
		const auto applyMute = [&](Data::DefaultNotify type, bool enabled) {
			const bool currentlyEnabled = !ns.isMuted(type);
			if (currentlyEnabled != enabled) {
				ns.defaultUpdate(type, Data::MuteValue{ .unmute = enabled, .forever = !enabled });
			}
		};
		applyMute(Data::DefaultNotify::User, s.tgNotifyPrivate);
		applyMute(Data::DefaultNotify::Group, s.tgNotifyGroups);
		applyMute(Data::DefaultNotify::Broadcast, s.tgNotifyChannels);
	}

	// ===== Telegram Core: Chats, Media & Storage =====
	cs.setLargeEmoji(s.tgLargeEmoji);
	cs.setReplaceEmoji(s.tgReplaceEmoji);
	cs.setSpellcheckerEnabled(s.tgSpellchecker);
	cs.setAutoDownloadDictionaries(s.tgAutoDownloadDictionaries);
	cs.setAskDownloadPath(s.tgAskDownloadPath);
	if (!s.tgDownloadPath.isEmpty() && cs.downloadPath() != s.tgDownloadPath) {
		cs.setDownloadPath(s.tgDownloadPath);
	}
	cs.setSendSubmitWay(s.sendOnEnter
		? Ui::InputSubmitSettings::Enter
		: Ui::InputSubmitSettings::CtrlEnter);
	if (_session) {
		auto &ad = _session->settings().autoDownload();
		using Src = Data::AutoDownload::Source;
		using Tp = Data::AutoDownload::Type;
		constexpr int64 kDefaultPhotoLimit = 10LL * 1024 * 1024;
		constexpr int64 kDefaultFileLimit = 10LL * 1024 * 1024;
		constexpr int64 kDefaultPlayLimit = 50LL * 1024 * 1024;
		ad.setBytesLimit(Src::User, Tp::Photo, s.tgAutoDownloadPhotoPrivate ? kDefaultPhotoLimit : 0);
		ad.setBytesLimit(Src::Group, Tp::Photo, s.tgAutoDownloadPhotoGroups ? kDefaultPhotoLimit : 0);
		ad.setBytesLimit(Src::Channel, Tp::Photo, s.tgAutoDownloadPhotoChannels ? kDefaultPhotoLimit : 0);
		ad.setBytesLimit(Src::User, Tp::File, s.tgAutoDownloadFilePrivate ? kDefaultFileLimit : 0);
		ad.setBytesLimit(Src::Group, Tp::File, s.tgAutoDownloadFileGroups ? kDefaultFileLimit : 0);
		ad.setBytesLimit(Src::Channel, Tp::File, s.tgAutoDownloadFileChannels ? kDefaultFileLimit : 0);
		for (auto src : { Src::User, Src::Group, Src::Channel }) {
			ad.setBytesLimit(src, Tp::AutoPlayGIF, s.tgAutoPlayGif ? kDefaultPlayLimit : 0);
			ad.setBytesLimit(src, Tp::AutoPlayVideo, s.tgAutoPlayVideo ? kDefaultPlayLimit : 0);
		}
		_session->saveSettingsDelayed();
	}

	// ===== Telegram Core: Calls & Audio =====
	cs.setCallPlaybackDeviceId(s.tgPlaybackDeviceId);
	cs.setCallCaptureDeviceId(s.tgCaptureDeviceId);
	cs.setCameraDeviceId(s.tgCameraDeviceId);
	cs.setCallOutputVolume(qBound(0, s.tgCallOutputVolume, 200));
	cs.setCallInputVolume(qBound(0, s.tgCallInputVolume, 200));
	cs.setCallAudioDuckingEnabled(s.tgCallAudioDucking);

	// ===== Telegram Core: Proxy flags =====
	applyProxyMode(s.tgProxyMode, s.tgTryIPv6, s.tgUseProxyForCalls);

	Core::App().saveSettings();

	// ===== AyuGram Preferences =====
	ayu.setUseGlobalGhostMode(s.useGlobalGhostMode);
	auto &ghost = _session ? AyuSettings::ghost(_session) : AyuSettings::ghost();
	ghost.setSendReadMessages(s.sendReadMessages);
	ghost.setSendReadStories(s.sendReadStories);
	ghost.setSendOnlinePackets(s.sendOnlinePackets);
	ghost.setSendUploadProgress(s.sendUploadProgress);
	ghost.setSendOfflinePacketAfterOnline(s.sendOfflineAfterOnline);
	ghost.setMarkReadAfterAction(s.markReadAfterAction);
	ghost.setUseScheduledMessages(s.useScheduledMessages);
	ghost.setSendWithoutSound(static_cast<SendWithoutSoundOption>(qBound(0, s.sendWithoutSoundMode, 2)));
	ghost.setSuggestGhostModeBeforeViewingStory(s.suggestGhostBeforeStory);
	if (ghost.isGhostModeActive() != s.ghostModeActive) {
		ghost.setGhostModeEnabled(s.ghostModeActive);
	}

	ayu.setSaveDeletedMessages(s.saveDeletedMessages);
	ayu.setSaveMessagesHistory(s.saveMessagesHistory);
	ayu.setSaveForBots(s.saveForBots);
	ayu.setLocalPremium(s.localPremium);
	ayu.setDisableAds(s.disableAds);

	ayu.setTranslationProvider(static_cast<TranslationProvider>(qBound(0, s.translationProvider, 3)));
	ayu.setShowPeerId(static_cast<PeerIdDisplay>(qBound(0, s.showPeerIdMode, 2)));
	ayu.setDisableStories(s.disableStories);
	ayu.setDisableOpenLinkWarning(s.disableOpenLinkWarning);
	ayu.setCollapseSimilarChannels(s.collapseSimilarChannels);
	ayu.setHideSimilarChannels(s.hideSimilarChannels);
	ayu.setDisableNotificationsDelay(s.disableNotificationsDelay);
	ayu.setFilterZalgo(s.filterZalgo);
	ayu.setImproveLinkPreviews(s.improveLinkPreviews);
	ayu.setShowMessageSeconds(s.showSeconds);
	ayu.setStickerConfirmation(s.stickerConfirmation);
	ayu.setGifConfirmation(s.gifConfirmation);
	ayu.setVoiceConfirmation(s.voiceConfirmation);
	ayu.setRoundConfirmation(s.roundConfirmation);
	ayu.setSpoofWebviewAsAndroid(s.spoofWebviewAsAndroid);
	ayu.setIncreaseWebviewHeight(s.increaseWebviewHeight);
	ayu.setIncreaseWebviewWidth(s.increaseWebviewWidth);

	ayu.setShowOnlyAddedEmojisAndStickers(s.showOnlyAddedEmojis);
	ayu.setUnlimitedRecentStickers(s.unlimitedRecentStickers);
	ayu.setShowChannelReactions(s.showChannelReactions);
	ayu.setShowGroupReactions(s.showGroupReactions);
	ayu.setShowPrivateChatReactions(s.showPrivateReactions);
	ayu.setChannelBottomButton(static_cast<ChannelBottomButton>(qBound(0, s.channelBottomButton, 2)));
	ayu.setQuickAdminShortcuts(s.quickAdminShortcuts);
	ayu.setDisableGreetingSticker(s.disableGreetingSticker);
	ayu.setShowMessageShot(s.showMessageShot);
	ayu.setReplaceBottomInfoWithIcons(s.replaceBottomInfoWithIcons);
	if (!s.deletedMark.isEmpty()) ayu.setDeletedMark(s.deletedMark);
	if (!s.editedMark.isEmpty()) ayu.setEditedMark(s.editedMark);
	ayu.setRemoveMessageTail(s.removeMessageTail);
	ayu.setHideFastShare(s.hideFastShare);
	ayu.setSimpleQuotesAndReplies(s.simpleQuotes);
	ayu.setSemiTransparentDeletedMessages(s.semiTransparentDeleted);
	ayu.setMessageBubbleRadius(qBound(0, s.messageBubbleRadius, 30));
	ayu.setWideMultiplier(qBound(1.0, s.wideMultiplier, 3.0));

	ayu.setHideNotificationBadge(s.hideNotificationBadge);
	ayu.setHideNotificationCounters(s.hideNotificationCounters);
	ayu.setHideAllChatsFolder(s.hideAllChatsFolder);
	ayu.setAvatarCorners(qBound(0, s.avatarCorners, 22));
	ayu.setSingleCornerRadius(s.singleCornerRadius);
	ayu.setMaterialSwitches(s.materialSwitches);
	ayu.setDisableCustomBackgrounds(s.disableCustomBackgrounds);
	ayu.setHidePremiumStatuses(s.hidePremiumStatuses);
	ayu.setMonoFont(s.monoFont.trimmed());
	ayu.setShowGhostToggleInTray(s.showGhostToggleInTray);
	ayu.setShowStreamerToggleInTray(s.showStreamerToggleInTray);
	ayu.setStreamerMode(s.streamerMode);
	ayu.setShowReactionsPanelInContextMenu(static_cast<ContextMenuVisibility>(qBound(0, s.ctxReactions, 2)));
	ayu.setShowViewsPanelInContextMenu(static_cast<ContextMenuVisibility>(qBound(0, s.ctxViews, 2)));
	ayu.setShowHideMessageInContextMenu(static_cast<ContextMenuVisibility>(qBound(0, s.ctxHideMessage, 2)));
	ayu.setShowUserMessagesInContextMenu(static_cast<ContextMenuVisibility>(qBound(0, s.ctxUserMessages, 2)));
	ayu.setShowMessageDetailsInContextMenu(static_cast<ContextMenuVisibility>(qBound(0, s.ctxMessageDetails, 2)));
	ayu.setShowRepeatMessageInContextMenu(static_cast<ContextMenuVisibility>(qBound(0, s.ctxRepeatMessage, 2)));
	ayu.setShowAddFilterInContextMenu(static_cast<ContextMenuVisibility>(qBound(0, s.ctxAddFilter, 2)));

	ayu.setFiltersEnabled(s.filtersEnabled);
	ayu.setFiltersEnabledInChats(s.filtersEnabledInChats);
	ayu.setHideFromBlocked(s.hideFromBlocked);
	ayu.setCrashReporting(s.crashReporting);

	AyuSettings::save();
}

SelfProfileInfo AyuGramBackend::selfProfile() const {
	SelfProfileInfo info;
	if (!_session) {
		return info;
	}
	const auto u = _session->user();
	info.firstName = u->firstName;
	info.lastName = u->lastName;
	info.username = u->username();
	info.bio = u->about();
	info.phone = u->phone().isEmpty() ? QString() : (QStringLiteral("+") + u->phone());
	return info;
}

void AyuGramBackend::updateSelfProfile(
		const QString &firstName,
		const QString &lastName,
		const QString &bio,
		const QString &username) {
	if (!_session) return;
	const QString fn = firstName.trimmed();
	const QString ln = lastName.trimmed();
	if (!fn.isEmpty()) {
		_session->api().request(MTPaccount_UpdateProfile(
			MTP_flags(MTPaccount_UpdateProfile::Flag::f_first_name | MTPaccount_UpdateProfile::Flag::f_last_name),
			MTP_string(fn),
			MTP_string(ln),
			MTPstring()
		)).done([this](const MTPUser &) {
			Q_EMIT settingsFeedback(true, QStringLiteral("Имя и фамилия обновлены."));
		}).fail([this](const MTP::Error &e) {
			Q_EMIT settingsFeedback(false, QStringLiteral("Ошибка обновления имени: %1").arg(e.type()));
		}).send();
	}
	if (_session->user()->about() != bio) {
		_session->api().saveSelfBio(bio);
	}
	QString cleanUser = username.trimmed();
	if (cleanUser.startsWith(QLatin1Char('@'))) {
		cleanUser = cleanUser.mid(1);
	}
	if (_session->user()->username() != cleanUser) {
		_session->api().request(MTPaccount_UpdateUsername(
			MTP_string(cleanUser)
		)).done([this](const MTPUser &) {
			Q_EMIT settingsFeedback(true, QStringLiteral("Имя пользователя (@username) обновлено."));
		}).fail([this](const MTP::Error &e) {
			Q_EMIT settingsFeedback(false, QStringLiteral("Ошибка смены @username: %1").arg(e.type()));
		}).send();
	}
}

void AyuGramBackend::updateSelfAvatar(const QString &filePath) {
	if (!_session || filePath.isEmpty()) return;
	QImage img(filePath);
	if (img.isNull()) {
		Q_EMIT settingsFeedback(false, QStringLiteral("Не удалось прочитать изображение: %1").arg(filePath));
		return;
	}
	Api::PeerPhoto::UserPhoto photo;
	photo.image = std::move(img);
	_session->api().peerPhoto().upload(_session->user(), std::move(photo), [this] {
		Q_EMIT settingsFeedback(true, QStringLiteral("Фото профиля обновлено."));
	});
}

void AyuGramBackend::logOutAccount() {
	if (!_session) return;
	Core::App().logoutWithChecks(&_session->account());
}

void AyuGramBackend::requestPrivacyAndSecurity() {
	if (!_session) return;
	_settingsLifetime.destroy();

	auto &up = _session->api().userPrivacy();
	auto &gp = _session->api().globalPrivacy();
	auto &sc = _session->api().sensitiveContent();
	auto &sd = _session->api().selfDestruct();
	auto &cp = _session->api().cloudPassword();
	auto &bp = _session->api().blockedPeers();

	using Key = Api::UserPrivacy::Key;
	const std::vector<Key> keys = {
		Key::PhoneNumber, Key::LastSeen, Key::ProfilePhoto, Key::Forwards,
		Key::Calls, Key::CallsPeer2Peer, Key::Invites, Key::Voices,
		Key::About, Key::Birthday,
	};
	for (const auto k : keys) {
		up.reload(k);
	}
	gp.reload();
	sc.reload(true);
	sd.reload();
	cp.reload();
	bp.reload();

	auto snap = std::make_shared<PrivacyRulesSnapshot>();
	snap->hasLocalPasscode = _session->domain().local().hasLocalPasscode();
	if (const auto st = cp.stateCurrent()) {
		snap->hasCloudPassword = st->hasPassword;
	}
	snap->archiveAndMuteNew = gp.archiveAndMuteCurrent();
	snap->hideReadTime = gp.hideReadTimeCurrent();
	snap->disableSensitiveContent = sc.enabledCurrent();
	snap->defaultHistoryTtlSec = static_cast<int>(sd.periodDefaultHistoryTTLCurrent());

	auto emitSnap = [this, snap] {
		Q_EMIT privacyAndSecurityLoaded(*snap);
	};

	auto bindKey = [&](Key k, PrivacyLevel PrivacyRulesSnapshot::*member) {
		up.value(k) | rpl::on_next([=](const Api::UserPrivacy::Rule &rule) {
			snap.get()->*member = fromPrivacyOption(rule.option);
			emitSnap();
		}, _settingsLifetime);
	};
	bindKey(Key::PhoneNumber, &PrivacyRulesSnapshot::phoneNumber);
	bindKey(Key::LastSeen, &PrivacyRulesSnapshot::lastSeen);
	bindKey(Key::ProfilePhoto, &PrivacyRulesSnapshot::profilePhoto);
	bindKey(Key::Forwards, &PrivacyRulesSnapshot::forwards);
	bindKey(Key::Calls, &PrivacyRulesSnapshot::calls);
	bindKey(Key::CallsPeer2Peer, &PrivacyRulesSnapshot::callsP2P);
	bindKey(Key::Invites, &PrivacyRulesSnapshot::invites);
	bindKey(Key::Voices, &PrivacyRulesSnapshot::voices);
	bindKey(Key::About, &PrivacyRulesSnapshot::about);
	bindKey(Key::Birthday, &PrivacyRulesSnapshot::birthday);

	gp.archiveAndMute() | rpl::on_next([=](bool v) {
		snap->archiveAndMuteNew = v;
		emitSnap();
	}, _settingsLifetime);
	gp.hideReadTime() | rpl::on_next([=](bool v) {
		snap->hideReadTime = v;
		emitSnap();
	}, _settingsLifetime);
	sc.enabled() | rpl::on_next([=](bool v) {
		snap->disableSensitiveContent = v;
		emitSnap();
	}, _settingsLifetime);
	sd.periodDefaultHistoryTTL() | rpl::on_next([=](TimeId sec) {
		snap->defaultHistoryTtlSec = static_cast<int>(sec);
		emitSnap();
	}, _settingsLifetime);
	sd.daysAccountTTL() | rpl::on_next([=](int days) {
		snap->accountTtlDays = days;
		emitSnap();
	}, _settingsLifetime);
	cp.state() | rpl::on_next([=](const Core::CloudPasswordState &st) {
		snap->hasCloudPassword = st.hasPassword;
		emitSnap();
	}, _settingsLifetime);

	bp.slice() | rpl::on_next([this](const Api::BlockedPeers::Slice &slice) {
		if (!_session) return;
		QVector<BlockedUserItem> out;
		out.reserve(slice.list.size());
		for (const auto &it : slice.list) {
			BlockedUserItem row;
			row.peerId = static_cast<PeerKey>(it.id.value);
			if (const auto p = _session->data().peerLoaded(it.id)) {
				row.displayName = p->name();
				row.username = p->username().isEmpty() ? QString() : (QStringLiteral("@") + p->username());
			} else {
				row.displayName = QStringLiteral("ID %1").arg(it.id.value);
			}
			out.append(row);
		}
		Q_EMIT blockedPeersLoaded(out);
	}, _settingsLifetime);

	// Also refresh local cache size stats asynchronously
	auto dbSmallSize = std::make_shared<qint64>(0);
	auto dbBigSize = std::make_shared<qint64>(0);
	_session->data().cache().statsOnMain() | rpl::on_next([this, dbSmallSize, dbBigSize](const Storage::Cache::Database::Stats &st) {
		*dbSmallSize = st.full.totalSize;
		_cachedStorageSizeText = formatByteSizeRu(*dbSmallSize + *dbBigSize);
		Q_EMIT localCacheSizeChanged(_cachedStorageSizeText);
	}, _settingsLifetime);
	_session->data().cacheBigFile().statsOnMain() | rpl::on_next([this, dbSmallSize, dbBigSize](const Storage::Cache::Database::Stats &st) {
		*dbBigSize = st.full.totalSize;
		_cachedStorageSizeText = formatByteSizeRu(*dbSmallSize + *dbBigSize);
		Q_EMIT localCacheSizeChanged(_cachedStorageSizeText);
	}, _settingsLifetime);

	emitSnap();
}

void AyuGramBackend::savePrivacyRules(const PrivacyRulesSnapshot &rules) {
	if (!_session) return;
	auto &up = _session->api().userPrivacy();
	using Key = Api::UserPrivacy::Key;
	auto saveKey = [&](Key k, PrivacyLevel lvl) {
		Api::UserPrivacy::Rule r;
		r.option = toPrivacyOption(lvl);
		up.save(k, r);
	};
	saveKey(Key::PhoneNumber, rules.phoneNumber);
	saveKey(Key::LastSeen, rules.lastSeen);
	saveKey(Key::ProfilePhoto, rules.profilePhoto);
	saveKey(Key::Forwards, rules.forwards);
	saveKey(Key::Calls, rules.calls);
	saveKey(Key::CallsPeer2Peer, rules.callsP2P);
	saveKey(Key::Invites, rules.invites);
	saveKey(Key::Voices, rules.voices);
	saveKey(Key::About, rules.about);
	saveKey(Key::Birthday, rules.birthday);

	auto &gp = _session->api().globalPrivacy();
	if (gp.archiveAndMuteCurrent() != rules.archiveAndMuteNew) {
		gp.updateArchiveAndMute(rules.archiveAndMuteNew);
	}
	if (gp.hideReadTimeCurrent() != rules.hideReadTime) {
		gp.updateHideReadTime(rules.hideReadTime);
	}
	auto &sc = _session->api().sensitiveContent();
	if (sc.canChangeCurrent() && sc.enabledCurrent() != rules.disableSensitiveContent) {
		sc.update(rules.disableSensitiveContent);
	}
	auto &sd = _session->api().selfDestruct();
	if (static_cast<int>(sd.periodDefaultHistoryTTLCurrent()) != rules.defaultHistoryTtlSec) {
		sd.updateDefaultHistoryTTL(static_cast<TimeId>(rules.defaultHistoryTtlSec));
	}
	if (rules.accountTtlDays > 0) {
		sd.updateAccountTTL(rules.accountTtlDays);
	}
	Q_EMIT settingsFeedback(true, QStringLiteral("Настройки конфиденциальности отправлены в Telegram."));
}

void AyuGramBackend::unblockPeer(PeerKey peerId) {
	if (!_session || peerId == 0) return;
	if (const auto peer = _session->data().peerLoaded(PeerId(peerId))) {
		_session->api().blockedPeers().unblock(peer, [this](bool ok) {
			if (ok && _session) {
				_session->api().blockedPeers().reload();
			}
		});
	}
}

void AyuGramBackend::requestActiveSessions() {
	if (!_session) return;
	auto &auths = _session->api().authorizations();
	auths.reload();

	auto ttlBox = std::make_shared<int>(180);
	auths.ttlDays() | rpl::on_next([this, ttlBox, &auths](int days) {
		*ttlBox = days;
		QVector<ActiveSessionItem> out;
		for (const auto &e : auths.list()) {
			ActiveSessionItem row;
			row.hash = e.hash;
			row.deviceModel = e.name;
			row.appName = e.info;
			row.platform = e.platform.isEmpty() ? e.system : e.platform;
			row.ip = e.ip;
			row.location = e.location;
			row.activeTime = e.active;
			row.isCurrent = (e.hash == 0);
			out.append(row);
		}
		Q_EMIT activeSessionsLoaded(out, *ttlBox);
	}, _settingsLifetime);

	auths.listValue() | rpl::on_next([this, ttlBox](const Api::Authorizations::List &list) {
		QVector<ActiveSessionItem> out;
		out.reserve(static_cast<int>(list.size()));
		for (const auto &e : list) {
			ActiveSessionItem row;
			row.hash = e.hash;
			row.deviceModel = e.name;
			row.appName = e.info;
			row.platform = e.platform.isEmpty() ? e.system : e.platform;
			row.ip = e.ip;
			row.location = e.location;
			row.activeTime = e.active;
			row.isCurrent = (e.hash == 0);
			out.append(row);
		}
		Q_EMIT activeSessionsLoaded(out, *ttlBox);
	}, _settingsLifetime);
}

void AyuGramBackend::terminateSession(quint64 hash) {
	if (!_session || hash == 0) return;
	_session->api().authorizations().requestTerminate(
		[this](const MTPBool &) {
			Q_EMIT settingsFeedback(true, QStringLiteral("Сессия завершена."));
			if (_session) _session->api().authorizations().reload();
		},
		[this](const MTP::Error &e) {
			Q_EMIT settingsFeedback(false, QStringLiteral("Ошибка завершения сессии: %1").arg(e.type()));
		},
		hash);
}

void AyuGramBackend::terminateAllOtherSessions() {
	if (!_session) return;
	_session->api().authorizations().requestTerminate(
		[this](const MTPBool &) {
			Q_EMIT settingsFeedback(true, QStringLiteral("Все остальные сессии завершены."));
			if (_session) _session->api().authorizations().reload();
		},
		[this](const MTP::Error &e) {
			Q_EMIT settingsFeedback(false, QStringLiteral("Ошибка: %1").arg(e.type()));
		},
		std::nullopt);
}

void AyuGramBackend::setSessionsTtlDays(int days) {
	if (!_session || days <= 0) return;
	_session->api().authorizations().updateTTL(days);
}

QVector<ChatFolderItem> AyuGramBackend::chatFolders() const {
	QVector<ChatFolderItem> out;
	if (!_session) return out;
	for (const auto &f : _session->data().chatsFilters().list()) {
		if (f.id() == 0) continue; // skip "All chats"
		ChatFolderItem item;
		item.id = f.id();
		item.title = f.titleText().text;
		const auto fl = f.flags();
		using F = Data::ChatFilter::Flag;
		item.includeContacts = (fl & F::Contacts) != 0;
		item.includeNonContacts = (fl & F::NonContacts) != 0;
		item.includeGroups = (fl & F::Groups) != 0;
		item.includeChannels = (fl & F::Channels) != 0;
		item.includeBots = (fl & F::Bots) != 0;
		item.excludeMuted = (fl & F::NoMuted) != 0;
		item.excludeRead = (fl & F::NoRead) != 0;
		item.excludeArchived = (fl & F::NoArchived) != 0;
		out.append(item);
	}
	return out;
}

void AyuGramBackend::saveChatFolder(const ChatFolderItem &folder) {
	if (!_session || folder.title.trimmed().isEmpty()) return;
	auto &filters = _session->data().chatsFilters();
	FilterId id = folder.id;
	if (id <= 0) {
		FilterId maxId = 1;
		for (const auto &f : filters.list()) {
			if (f.id() > maxId) maxId = f.id();
		}
		id = maxId + 1;
	}
	using F = Data::ChatFilter::Flag;
	Data::ChatFilter::Flags fl;
	if (folder.includeContacts) fl |= F::Contacts;
	if (folder.includeNonContacts) fl |= F::NonContacts;
	if (folder.includeGroups) fl |= F::Groups;
	if (folder.includeChannels) fl |= F::Channels;
	if (folder.includeBots) fl |= F::Bots;
	if (folder.excludeMuted) fl |= F::NoMuted;
	if (folder.excludeRead) fl |= F::NoRead;
	if (folder.excludeArchived) fl |= F::NoArchived;

	Data::ChatFilterTitle title;
	title.text = TextWithEntities{ folder.title.trimmed() };
	Data::ChatFilter cf(id, title, QString(), std::nullopt, fl, {}, {}, {});
	filters.set(cf);
	_session->api().request(MTPmessages_UpdateDialogFilter(
		MTP_flags(MTPmessages_UpdateDialogFilter::Flag::f_filter),
		MTP_int(id),
		cf.tl()
	)).done([this](const MTPBool &) {
		Q_EMIT chatFoldersChanged();
		Q_EMIT settingsFeedback(true, QStringLiteral("Папка сохранена в Telegram."));
	}).fail([this](const MTP::Error &e) {
		Q_EMIT settingsFeedback(false, QStringLiteral("Ошибка сохранения папки: %1").arg(e.type()));
	}).send();
}

void AyuGramBackend::deleteChatFolder(int folderId) {
	if (!_session || folderId <= 0) return;
	_session->data().chatsFilters().remove(folderId);
	_session->api().request(MTPmessages_UpdateDialogFilter(
		MTP_flags(0),
		MTP_int(folderId),
		MTPDialogFilter()
	)).done([this](const MTPBool &) {
		Q_EMIT chatFoldersChanged();
		Q_EMIT settingsFeedback(true, QStringLiteral("Папка удалена."));
	}).fail([this](const MTP::Error &e) {
		Q_EMIT settingsFeedback(false, QStringLiteral("Ошибка удаления папки: %1").arg(e.type()));
	}).send();
}

QVector<MediaDeviceItem> AyuGramBackend::mediaDevices(int kind) const {
	QVector<MediaDeviceItem> out;
	out.append(MediaDeviceItem{ QString(), QStringLiteral("По умолчанию (системное)") });
	Webrtc::DeviceType dt = Webrtc::DeviceType::Playback;
	if (kind == 1) dt = Webrtc::DeviceType::Capture;
	else if (kind == 2) dt = Webrtc::DeviceType::Camera;
	for (const auto &d : Core::App().mediaDevices().devices(dt)) {
		out.append(MediaDeviceItem{ d.id, d.name });
	}
	return out;
}

QVector<ProxyServerItem> AyuGramBackend::proxyServers() const {
	QVector<ProxyServerItem> out;
	const auto &px = Core::App().settings().proxy();
	const auto sel = px.selected();
	for (const auto &p : px.list()) {
		ProxyServerItem row;
		row.type = toIntProxyType(p.type);
		row.host = p.host;
		row.port = static_cast<int>(p.port);
		row.user = p.user;
		row.passwordOrSecret = p.password;
		row.selected = (p == sel);
		out.append(row);
	}
	return out;
}

void AyuGramBackend::addOrSelectProxy(const ProxyServerItem &item) {
	if (item.host.trimmed().isEmpty() || item.port <= 0) {
		return;
	}
	MTP::ProxyData p;
	p.type = fromIntProxyType(item.type);
	p.host = item.host.trimmed();
	p.port = static_cast<uint32>(item.port);
	p.user = item.user;
	p.password = item.passwordOrSecret;

	auto &px = Core::App().settings().proxy();
	if (px.indexInList(p) < 0) {
		px.addToList(p);
	}
	Core::App().setCurrentProxy(p, MTP::ProxyData::Settings::Enabled);
	Core::App().saveSettings();
	Q_EMIT proxyServersChanged();
	Q_EMIT settingsFeedback(true, QStringLiteral("Прокси %1:%2 применён.").arg(p.host).arg(p.port));
}

void AyuGramBackend::removeProxy(int index) {
	auto &px = Core::App().settings().proxy();
	auto &list = px.list();
	if (index < 0 || index >= static_cast<int>(list.size())) return;
	const auto target = list[index];
	[[maybe_unused]] const auto removed = px.removeFromList(target);
	if (px.selected() == target) {
		Core::App().setCurrentProxy(MTP::ProxyData{}, MTP::ProxyData::Settings::System);
	}
	Core::App().saveSettings();
	Q_EMIT proxyServersChanged();
}

void AyuGramBackend::selectProxy(int index) {
	auto &px = Core::App().settings().proxy();
	const auto &list = px.list();
	if (index < 0 || index >= static_cast<int>(list.size())) return;
	Core::App().setCurrentProxy(list[index], MTP::ProxyData::Settings::Enabled);
	Core::App().saveSettings();
	Q_EMIT proxyServersChanged();
}

void AyuGramBackend::applyProxyMode(int mode, bool tryIPv6, bool useForCalls) {
	auto &px = Core::App().settings().proxy();
	px.setTryIPv6(tryIPv6);
	px.setUseProxyForCalls(useForCalls);
	MTP::ProxyData::Settings target = MTP::ProxyData::Settings::System;
	if (mode == 0) target = MTP::ProxyData::Settings::Disabled;
	else if (mode == 2) target = MTP::ProxyData::Settings::Enabled;

	if (px.settings() != target) {
		const auto sel = (target == MTP::ProxyData::Settings::Enabled) ? px.selected() : MTP::ProxyData{};
		Core::App().setCurrentProxy(sel, target);
	}
}

QVector<RegexFilterItem> AyuGramBackend::ayuRegexFilters() const {
	QVector<RegexFilterItem> out;
	for (const auto &f : AyuDatabase::getAllRegexFilters()) {
		RegexFilterItem row;
		row.idHex = QString::fromLatin1(QByteArray(f.id.data(), static_cast<int>(f.id.size())).toHex());
		row.pattern = QString::fromStdString(f.text);
		row.enabled = f.enabled;
		row.reversed = f.reversed;
		row.caseInsensitive = f.caseInsensitive;
		row.dialogId = f.dialogId.value_or(0);
		out.append(row);
	}
	return out;
}

void AyuGramBackend::addAyuRegexFilter(const QString &pattern, bool caseInsensitive, bool reversed) {
	if (pattern.trimmed().isEmpty()) return;
	RegexFilter f;
	const QByteArray uuidBytes = QUuid::createUuid().toRfc4122();
	f.id.assign(uuidBytes.constData(), uuidBytes.constData() + uuidBytes.size());
	f.text = pattern.toStdString();
	f.enabled = true;
	f.caseInsensitive = caseInsensitive;
	f.reversed = reversed;
	f.dialogId = std::nullopt;
	AyuDatabase::addRegexFilter(f);
	FiltersCacheController::rebuildCache();
	FiltersCacheController::fireUpdate();
	Q_EMIT ayuRegexFiltersChanged();
}

void AyuGramBackend::toggleAyuRegexFilter(const QString &idHex, bool enabled) {
	const QByteArray raw = QByteArray::fromHex(idHex.toLatin1());
	std::vector<char> id(raw.constData(), raw.constData() + raw.size());
	auto f = AyuDatabase::getById(id);
	if (f.id.empty()) return;
	f.enabled = enabled;
	AyuDatabase::updateRegexFilter(f);
	FiltersCacheController::rebuildCache();
	FiltersCacheController::fireUpdate();
	Q_EMIT ayuRegexFiltersChanged();
}

void AyuGramBackend::deleteAyuRegexFilter(const QString &idHex) {
	const QByteArray raw = QByteArray::fromHex(idHex.toLatin1());
	std::vector<char> id(raw.constData(), raw.constData() + raw.size());
	AyuDatabase::deleteFilter(id);
	AyuDatabase::deleteExclusionsByFilterId(id);
	FiltersCacheController::rebuildCache();
	FiltersCacheController::fireUpdate();
	Q_EMIT ayuRegexFiltersChanged();
}

void AyuGramBackend::clearAyuRegexFilters() {
	AyuDatabase::deleteAllFilters();
	AyuDatabase::deleteAllExclusions();
	FiltersCacheController::rebuildCache();
	FiltersCacheController::fireUpdate();
	Q_EMIT ayuRegexFiltersChanged();
}

QString AyuGramBackend::localCacheSizeText() const {
	return _cachedStorageSizeText;
}

void AyuGramBackend::clearLocalCache() {
	if (!_session) return;
	_session->data().cache().clear();
	_session->data().cacheBigFile().clear();
	Ui::Emoji::ClearIrrelevantCache();
	_cachedStorageSizeText = QStringLiteral("0 МБ");
	Q_EMIT localCacheSizeChanged(_cachedStorageSizeText);
	Q_EMIT settingsFeedback(true, QStringLiteral("Локальный кэш Telegram очищен."));
}

void AyuGramBackend::registerUrlScheme() {
	Core::Application::RegisterUrlScheme();
	Q_EMIT settingsFeedback(true, QStringLiteral("Протокол tg:// зарегистрирован в системе."));
}

void AyuGramBackend::resetAyuSettings() {
	AyuSettings::reset();
	Q_EMIT settingsFeedback(true, QStringLiteral("Настройки AyuGram сброшены к значениям по умолчанию."));
}

} // namespace Nostalgy
