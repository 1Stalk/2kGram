#pragma once

#include "2kgram/model/types.h"
#include "2kgram/packs/sound_manager.h"

#include <QtWidgets/QDialog>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QRadioButton;
class QSpinBox;
class QStackedWidget;
class QTabWidget;

namespace Gram2k {

class IShellBackend;

// Full QIP 2010 Preferences dialog carrying:
// - All Telegram Desktop sections (Account, Notifications, Privacy & Security, Chats & Media,
//   Folders, Devices, Calls, Advanced & Proxy)
// - Dedicated "AyuGram Preferences" section with sub-tabs matching AyuGramDesktop
// - Dedicated "2kGram Preferences" section with sub-tabs (Smilies & Sounds, QIP UI, Updates)
class PreferencesDialog : public QDialog {
	Q_OBJECT

public:
	enum SectionIndex {
		SecAccount = 0,
		SecNotifications = 1,
		SecPrivacy = 2,
		SecChatsMedia = 3,
		SecFolders = 4,
		SecDevices = 5,
		SecCalls = 6,
		SecAdvanced = 7,
		SecAyuGram = 8,
		SecGram2k = 9,
	};

	explicit PreferencesDialog(
		const SettingsSnapshot &initial,
		IShellBackend *backend = nullptr,
		QWidget *parent = nullptr);
	~PreferencesDialog() override = default;

	[[nodiscard]] SettingsSnapshot snapshot() const;
	void selectSection(int index, int subTabIndex = -1);

Q_SIGNALS:
	void settingsApplied(const SettingsSnapshot &settings);
	void openNativeTelegramSettingsRequested();
	void openNativeSectionRequested(const QString &sectionKey);
	void packSetupRequested();
	void checkUpdatesRequested();
	void previewSoundRequested(SoundEvent ev);
	void previewIncomingVariantRequested(bool useUhOh);

private:
	void setupUi();
	void bindBackend();
	void loadFromSnapshot(const SettingsSnapshot &s);
	void refreshDynamicLists();
	void showFeedbackBanner(bool ok, const QString &text);

	QWidget *wrapScrollable(QWidget *inner);
	QWidget *buildAccountPage();
	QWidget *buildNotificationsPage();
	QWidget *buildPrivacyPage();
	QWidget *buildChatsMediaPage();
	QWidget *buildFoldersPage();
	QWidget *buildDevicesPage();
	QWidget *buildCallsPage();
	QWidget *buildAdvancedPage();
	QWidget *buildAyuGramPage();
	QWidget *buildGram2kPage();

	void populatePrivacyUi(const PrivacyRulesSnapshot &rules);
	void refreshBlockedList(const QVector<BlockedUserItem> &peers);
	void refreshSessionsList(const QVector<ActiveSessionItem> &sessions, int ttlDays);
	void refreshFoldersList();
	void refreshProxyList();
	void refreshRegexFiltersList();

	SettingsSnapshot _initial;
	IShellBackend *_backend = nullptr;

	QListWidget *_nav = nullptr;
	QLabel *_sectionHeader = nullptr;
	QLabel *_feedbackLabel = nullptr;
	QStackedWidget *_pages = nullptr;

	// Sub-tab widgets for programmatic preview/navigation
	QTabWidget *_tabsPrivacy = nullptr;
	QTabWidget *_tabsChatsMedia = nullptr;
	QTabWidget *_tabsAdvanced = nullptr;
	QTabWidget *_tabsAyuGram = nullptr;
	QTabWidget *_tabsGram2k = nullptr;

	// ===== 0. Account =====
	QLineEdit *_edFirstName = nullptr;
	QLineEdit *_edLastName = nullptr;
	QLineEdit *_edUsername = nullptr;
	QPlainTextEdit *_edBio = nullptr;
	QLabel *_lblPhone = nullptr;

	// ===== 1. Telegram Notifications =====
	QCheckBox *_cbTgDesktopNotify = nullptr;
	QCheckBox *_cbTgSoundNotify = nullptr;
	QCheckBox *_cbTgFlashBounce = nullptr;
	QComboBox *_cmbTgNotifyView = nullptr;
	QCheckBox *_cbTgIncludeMuted = nullptr;
	QCheckBox *_cbTgIncludeMutedFolders = nullptr;
	QCheckBox *_cbTgCountMessages = nullptr;
	QCheckBox *_cbTgNotifyPinned = nullptr;
	QCheckBox *_cbTgNotifyPrivate = nullptr;
	QCheckBox *_cbTgNotifyGroups = nullptr;
	QCheckBox *_cbTgNotifyChannels = nullptr;

	// ===== 2. Privacy & Security =====
	QComboBox *_cmbPrivPhone = nullptr;
	QComboBox *_cmbPrivLastSeen = nullptr;
	QComboBox *_cmbPrivPhoto = nullptr;
	QComboBox *_cmbPrivForwards = nullptr;
	QComboBox *_cmbPrivCalls = nullptr;
	QComboBox *_cmbPrivCallsP2P = nullptr;
	QComboBox *_cmbPrivInvites = nullptr;
	QComboBox *_cmbPrivVoices = nullptr;
	QComboBox *_cmbPrivAbout = nullptr;
	QComboBox *_cmbPrivBirthday = nullptr;
	QCheckBox *_cbPrivArchiveNew = nullptr;
	QCheckBox *_cbPrivHideReadTime = nullptr;
	QCheckBox *_cbPrivSensitive = nullptr;
	QComboBox *_cmbDefaultHistoryTtl = nullptr;
	QComboBox *_cmbAccountTtl = nullptr;
	QLabel *_lblLocalPasscodeStatus = nullptr;
	QLabel *_lblCloudPassStatus = nullptr;
	QListWidget *_listBlocked = nullptr;
	QVector<BlockedUserItem> _blockedPeers;

	// ===== 3. Chats, Media & Storage =====
	QCheckBox *_cbTgLargeEmoji = nullptr;
	QCheckBox *_cbTgReplaceEmoji = nullptr;
	QCheckBox *_cbTgSpellchecker = nullptr;
	QCheckBox *_cbTgAutoDownloadDict = nullptr;
	QCheckBox *_cbTgAutoPlayGif = nullptr;
	QCheckBox *_cbTgAutoPlayVideo = nullptr;
	QCheckBox *_cbTgAskDownloadPath = nullptr;
	QLineEdit *_edTgDownloadPath = nullptr;
	QLabel *_lblCacheSize = nullptr;
	QCheckBox *_cbAdPhotoPriv = nullptr;
	QCheckBox *_cbAdPhotoGrp = nullptr;
	QCheckBox *_cbAdPhotoCh = nullptr;
	QCheckBox *_cbAdFilePriv = nullptr;
	QCheckBox *_cbAdFileGrp = nullptr;
	QCheckBox *_cbAdFileCh = nullptr;

	// ===== 4. Chat Folders =====
	QListWidget *_listFolders = nullptr;
	QVector<ChatFolderItem> _folders;
	QLineEdit *_edFolderTitle = nullptr;
	QCheckBox *_cbFldContacts = nullptr;
	QCheckBox *_cbFldNonContacts = nullptr;
	QCheckBox *_cbFldGroups = nullptr;
	QCheckBox *_cbFldChannels = nullptr;
	QCheckBox *_cbFldBots = nullptr;
	QCheckBox *_cbFldExclMuted = nullptr;
	QCheckBox *_cbFldExclRead = nullptr;
	QCheckBox *_cbFldExclArchived = nullptr;

	// ===== 5. Devices / Sessions =====
	QListWidget *_listSessions = nullptr;
	QVector<ActiveSessionItem> _sessions;
	QComboBox *_cmbSessionsTtl = nullptr;

	// ===== 6. Calls & Audio =====
	QComboBox *_cmbPlaybackDev = nullptr;
	QComboBox *_cmbCaptureDev = nullptr;
	QComboBox *_cmbCameraDev = nullptr;
	QSpinBox *_spnCallOutVol = nullptr;
	QSpinBox *_spnCallInVol = nullptr;
	QCheckBox *_cbCallDucking = nullptr;

	// ===== 7. Advanced & Proxy =====
	QComboBox *_cmbProxyMode = nullptr;
	QCheckBox *_cbTryIPv6 = nullptr;
	QCheckBox *_cbProxyForCalls = nullptr;
	QListWidget *_listProxies = nullptr;
	QComboBox *_cmbNewProxyType = nullptr;
	QLineEdit *_edNewProxyHost = nullptr;
	QSpinBox *_spnNewProxyPort = nullptr;
	QLineEdit *_edNewProxyUser = nullptr;
	QLineEdit *_edNewProxyPass = nullptr;
	QCheckBox *_cbAutostart = nullptr;
	QComboBox *_cmbWorkMode = nullptr;
	QCheckBox *_cbHwAccelVideo = nullptr;
	QCheckBox *_cbPowerSaving = nullptr;
	QLabel *_lblLanguage = nullptr;

	// ===== 8. AyuGram Preferences =====
	// Tab 0: Ghost Mode & Spy
	QCheckBox *_cbAyuGlobalGhost = nullptr;
	QCheckBox *_cbGhostActive = nullptr;
	QCheckBox *_cbSendReadMsg = nullptr;
	QCheckBox *_cbSendReadStories = nullptr;
	QCheckBox *_cbSendOnline = nullptr;
	QCheckBox *_cbSendTyping = nullptr;
	QCheckBox *_cbSendOfflineAfter = nullptr;
	QCheckBox *_cbMarkReadAfterAction = nullptr;
	QCheckBox *_cbUseScheduled = nullptr;
	QComboBox *_cmbSendWithoutSound = nullptr;
	QCheckBox *_cbSuggestGhostStory = nullptr;
	QCheckBox *_cbSaveDeleted = nullptr;
	QCheckBox *_cbSaveHistory = nullptr;
	QCheckBox *_cbSaveForBots = nullptr;
	QCheckBox *_cbLocalPremium = nullptr;
	QCheckBox *_cbDisableAds = nullptr;

	// Tab 1: General & WebView
	QComboBox *_cmbTransProvider = nullptr;
	QComboBox *_cmbPeerIdMode = nullptr;
	QCheckBox *_cbDisableStories = nullptr;
	QCheckBox *_cbDisableLinkWarn = nullptr;
	QCheckBox *_cbCollapseSimilar = nullptr;
	QCheckBox *_cbHideSimilar = nullptr;
	QCheckBox *_cbNoNotifyDelay = nullptr;
	QCheckBox *_cbFilterZalgo = nullptr;
	QCheckBox *_cbImproveLinkPrev = nullptr;
	QCheckBox *_cbShowSeconds = nullptr;
	QCheckBox *_cbConfirmSticker = nullptr;
	QCheckBox *_cbConfirmGif = nullptr;
	QCheckBox *_cbConfirmVoice = nullptr;
	QCheckBox *_cbConfirmRound = nullptr;
	QCheckBox *_cbSpoofWebview = nullptr;
	QCheckBox *_cbWebviewHeight = nullptr;
	QCheckBox *_cbWebviewWidth = nullptr;

	// Tab 2: Chats & Messages
	QCheckBox *_cbOnlyAddedEmojis = nullptr;
	QCheckBox *_cbUnlimitedRecent = nullptr;
	QCheckBox *_cbReactChannels = nullptr;
	QCheckBox *_cbReactGroups = nullptr;
	QCheckBox *_cbReactPrivate = nullptr;
	QComboBox *_cmbChannelBottom = nullptr;
	QCheckBox *_cbQuickAdmin = nullptr;
	QCheckBox *_cbDisableGreeting = nullptr;
	QCheckBox *_cbMessageShot = nullptr;
	QCheckBox *_cbReplaceMarksIcons = nullptr;
	QLineEdit *_edDeletedMark = nullptr;
	QLineEdit *_edEditedMark = nullptr;
	QCheckBox *_cbRemoveMsgTail = nullptr;
	QCheckBox *_cbHideFastShare = nullptr;
	QCheckBox *_cbSimpleQuotes = nullptr;
	QCheckBox *_cbSemiTransDeleted = nullptr;
	QSpinBox *_spnBubbleRadius = nullptr;
	QDoubleSpinBox *_spnWideMult = nullptr;

	// Tab 3: Appearance & Context Menu
	QCheckBox *_cbHideNotifyBadge = nullptr;
	QCheckBox *_cbHideNotifyCounters = nullptr;
	QCheckBox *_cbHideAllChats = nullptr;
	QSpinBox *_spnAvatarCorners = nullptr;
	QCheckBox *_cbSingleCornerRad = nullptr;
	QCheckBox *_cbMaterialSwitches = nullptr;
	QCheckBox *_cbDisableCustomBg = nullptr;
	QCheckBox *_cbHidePremiumStatus = nullptr;
	QLineEdit *_edMonoFont = nullptr;
	QCheckBox *_cbGhostInTray = nullptr;
	QCheckBox *_cbStreamerInTray = nullptr;
	QCheckBox *_cbStreamerMode = nullptr;
	QComboBox *_cmbCtxReactions = nullptr;
	QComboBox *_cmbCtxViews = nullptr;
	QComboBox *_cmbCtxHideMsg = nullptr;
	QComboBox *_cmbCtxUserMsgs = nullptr;
	QComboBox *_cmbCtxDetails = nullptr;
	QComboBox *_cmbCtxRepeat = nullptr;
	QComboBox *_cmbCtxAddFilter = nullptr;

	// Tab 4: Filters & Other
	QCheckBox *_cbFiltersEnabled = nullptr;
	QCheckBox *_cbFiltersInChats = nullptr;
	QCheckBox *_cbHideBlocked = nullptr;
	QListWidget *_listRegexFilters = nullptr;
	QVector<RegexFilterItem> _regexFilters;
	QLineEdit *_edNewRegex = nullptr;
	QCheckBox *_cbNewRegexCaseIns = nullptr;
	QCheckBox *_cbNewRegexReversed = nullptr;
	QCheckBox *_cbCrashReporting = nullptr;

	// ===== 9. 2kGram Preferences =====
	// Tab 0: Smilies & Sounds (Kolobok + QIP 2010)
	QCheckBox *_cbConvertSmiliesOnSend = nullptr;
	QCheckBox *_cbRenderEmojiAsKolobok = nullptr;
	QCheckBox *_cbPlaySounds = nullptr;
	QCheckBox *_cbSoundIncoming = nullptr;
	QRadioButton *_rbIncomingUhOh = nullptr;
	QRadioButton *_rbIncomingQip = nullptr;
	QCheckBox *_cbSoundMuteActiveChat = nullptr;
	QCheckBox *_cbSoundOutgoing = nullptr;
	QCheckBox *_cbSoundOnline = nullptr;
	QCheckBox *_cbSoundStartup = nullptr;

	// Tab 1: Windows & QIP Interface
	QComboBox *_cmbChatMode = nullptr;
	QCheckBox *_cbCompactMode = nullptr;
	QCheckBox *_cbSendOnEnter = nullptr;
	QCheckBox *_cbShowPopups = nullptr;
	QSpinBox *_spnPopupSec = nullptr;
	QCheckBox *_cbFlashUnread = nullptr;
	QCheckBox *_cbHideNative = nullptr;
	QCheckBox *_cbShowOffline = nullptr;
	QCheckBox *_cbShowGroups = nullptr;
	QCheckBox *_cbShowCounters = nullptr;
	QCheckBox *_cbSortRecent = nullptr;
	QLineEdit *_edSkinPath = nullptr;
	QSpinBox *_spnFontSize = nullptr;
	QCheckBox *_cbForceLightTitle = nullptr;
	QCheckBox *_cbShowReactions = nullptr;

	// Tab 2: Updates
	QCheckBox *_cbAutoCheckUpdates = nullptr;
	QLineEdit *_edUpdateFeedUrl = nullptr;
};

} // namespace Gram2k
