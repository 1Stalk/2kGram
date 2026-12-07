#pragma once

#include "nostalgy/model/types.h"
#include "nostalgy/packs/sound_manager.h"

#include <QtWidgets/QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QRadioButton;
class QSpinBox;
class QStackedWidget;

namespace Nostalgy {

// QIP 2010 Preferences dialog (TFRMPREFS) carrying Telegram + AyuGram + NostalgyGram settings
class PreferencesDialog : public QDialog {
	Q_OBJECT

public:
	explicit PreferencesDialog(const SettingsSnapshot &initial, QWidget *parent = nullptr);
	~PreferencesDialog() override = default;

	[[nodiscard]] SettingsSnapshot snapshot() const;
	void selectSection(int index);

Q_SIGNALS:
	void settingsApplied(const SettingsSnapshot &settings);
	void openNativeTelegramSettingsRequested();
	void packSetupRequested();
	void checkUpdatesRequested();
	void previewSoundRequested(SoundEvent ev);
	void previewIncomingVariantRequested(bool useUhOh);

private:
	void setupUi();
	void loadFromSnapshot(const SettingsSnapshot &s);
	QWidget *buildGeneralPage();
	QWidget *buildContactListPage();
	QWidget *buildMessagingPage();
	QWidget *buildEventsPage();
	QWidget *buildGhostModePage();
	QWidget *buildAyuHistoryPage();
	QWidget *buildAppearancePage();
	QWidget *buildConnectionPage();

	SettingsSnapshot _initial;
	QListWidget *_nav = nullptr;
	QLabel *_sectionHeader = nullptr;
	QStackedWidget *_pages = nullptr;

	// General
	QCheckBox *_cbAutostart = nullptr;
	QCheckBox *_cbShowTray = nullptr;
	QCheckBox *_cbHideNative = nullptr;
	QCheckBox *_cbDisableAds = nullptr;
	QCheckBox *_cbDisableStories = nullptr;
	QCheckBox *_cbDisableLinkWarn = nullptr;
	QCheckBox *_cbAutoCheckUpdates = nullptr;

	// Contact List
	QCheckBox *_cbShowOffline = nullptr;
	QCheckBox *_cbShowGroups = nullptr;
	QCheckBox *_cbShowCounters = nullptr;
	QCheckBox *_cbSortRecent = nullptr;

	// Messaging
	QComboBox *_cmbChatMode = nullptr;
	QCheckBox *_cbCompactMode = nullptr;
	QCheckBox *_cbSendOnEnter = nullptr;
	QCheckBox *_cbShowSeconds = nullptr;
	QCheckBox *_cbSimpleQuotes = nullptr;
	QCheckBox *_cbConvertSmiliesOnSend = nullptr;
	QCheckBox *_cbRenderEmojiAsKolobok = nullptr;

	// Events & Sounds
	QCheckBox *_cbShowPopups = nullptr;
	QSpinBox *_spnPopupSec = nullptr;
	QCheckBox *_cbPlaySounds = nullptr;
	QCheckBox *_cbSoundIncoming = nullptr;
	QRadioButton *_rbIncomingUhOh = nullptr;
	QRadioButton *_rbIncomingQip = nullptr;
	QCheckBox *_cbSoundOutgoing = nullptr;
	QCheckBox *_cbSoundOnline = nullptr;
	QCheckBox *_cbSoundStartup = nullptr;
	QCheckBox *_cbNoNotifyDelay = nullptr;
	QCheckBox *_cbFlashUnread = nullptr;

	// AyuGram Ghost Mode
	QCheckBox *_cbGhostActive = nullptr;
	QCheckBox *_cbSendReadMsg = nullptr;
	QCheckBox *_cbSendReadStories = nullptr;
	QCheckBox *_cbSendOnline = nullptr;
	QCheckBox *_cbSendTyping = nullptr;
	QCheckBox *_cbSendOfflineAfter = nullptr;
	QCheckBox *_cbMarkReadAfterAction = nullptr;
	QCheckBox *_cbUseScheduled = nullptr;
	QCheckBox *_cbSilentInGhost = nullptr;

	// AyuGram History & Protection
	QCheckBox *_cbSaveDeleted = nullptr;
	QCheckBox *_cbSaveHistory = nullptr;
	QCheckBox *_cbSaveForBots = nullptr;
	QCheckBox *_cbSemiTransDeleted = nullptr;
	QLineEdit *_edDeletedMark = nullptr;
	QLineEdit *_edEditedMark = nullptr;
	QCheckBox *_cbFiltersEnabled = nullptr;
	QCheckBox *_cbHideBlocked = nullptr;
	QCheckBox *_cbStreamerMode = nullptr;
	QCheckBox *_cbGhostInTray = nullptr;

	// Appearance
	QLineEdit *_edSkinPath = nullptr;
	QSpinBox *_spnFontSize = nullptr;
	QCheckBox *_cbForceLightTitle = nullptr;
	QCheckBox *_cbShowReactions = nullptr;

	// Connection
	QComboBox *_cmbProxyType = nullptr;
	QLineEdit *_edProxyHost = nullptr;
	QSpinBox *_spnProxyPort = nullptr;
	QLineEdit *_edProxyUser = nullptr;
};

} // namespace Nostalgy
