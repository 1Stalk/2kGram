#pragma once

#include "2kgram/model/types.h"

#include <QtCore/QString>
#include <QtGui/QColor>
#include <QtGui/QFont>
#include <QtGui/QIcon>
#include <QtGui/QPixmap>

namespace Gram2k::Theme {

// QIP 2010 (QIP 2005 skin) exact design tokens from icolors.ini + screenshots
namespace Colors {
inline const QColor WindowFace(0xF0, 0xF0, 0xF0);
inline const QColor ClassicFace(0xD4, 0xD0, 0xC8);
inline const QColor BorderDark(0xA0, 0xA0, 0xA0);
inline const QColor BorderLight(0xFF, 0xFF, 0xFF);

// Pale-blue list & chat wash
inline const QColor ListGradLeft(0xF7, 0xFB, 0xFF);
inline const QColor ListGradRight(0xE2, 0xF0, 0xFF);
inline const QColor ChatGradLeft(0xFA, 0xFD, 0xFF);
inline const QColor ChatGradRight(0xDC, 0xEE, 0xFF);

// Contact list text & selection (icolors.ini)
inline const QColor GroupName(0x00, 0x40, 0x80);
inline const QColor GroupOnlineCount(0x00, 0x00, 0xFF);
inline const QColor ContactOnline(0x60, 0x00, 0xFF);
inline const QColor ContactOffline(0xFF, 0x00, 0x00);
inline const QColor ContactSelectedText(0x00, 0x00, 0xFF);
inline const QColor FocusTop(0xC0, 0xD9, 0xF4);
inline const QColor FocusBottom(0xFF, 0xFF, 0xFF);
inline const QColor FocusBorder(0x35, 0x7E, 0xC9);

// Toolbar & bottom bar buttons
inline const QColor ToolCheckedFill(0xDC, 0xF0, 0xFF);
inline const QColor ToolCheckedBorder(0x99, 0xD1, 0xFF);
inline const QColor ToolHoverFill(0xE8, 0xF4, 0xFF);
inline const QColor ToolHoverBorder(0xA6, 0xCA, 0xF0);
inline const QColor BarBtnTop(0xF6, 0xFA, 0xFF);
inline const QColor BarBtnBottom(0xDF, 0xEE, 0xFF);
inline const QColor BarBtnBorder(0xB8, 0xD4, 0xF0);

// Tabs (icolors.ini 20..29)
inline const QColor TabBorderLight(0xFF, 0xFF, 0xFF);
inline const QColor TabBorderDark(0x70, 0x70, 0x70);
inline const QColor TabInactiveTop(0xE5, 0xE3, 0xDE);
inline const QColor TabInactiveBottom(0xD4, 0xD0, 0xC8);
inline const QColor TabActiveTop(0xFF, 0xFF, 0xFF);
inline const QColor TabActiveBottom(0xE6, 0xE4, 0xDF);
inline const QColor TabActiveAccent(0x00, 0x00, 0xFF);
inline const QColor TabActiveHighlight(0xA6, 0xCA, 0xF0);

// Messages (icolors.ini 16..17)
inline const QColor MsgIncomingHeader(0xFF, 0x00, 0x00);
inline const QColor MsgOutgoingHeader(0x00, 0x00, 0xFF);
inline const QColor MsgText(0x00, 0x00, 0x00);
inline const QColor MsgMeta(0x66, 0x66, 0x66);
inline const QColor MsgDeletedTag(0xA8, 0x00, 0x00);

// Popup toast (TFRMFADE)
inline const QColor PopupHeaderTop(0xB7, 0xE8, 0x78);
inline const QColor PopupHeaderBottom(0xBA, 0xE8, 0x7F);
inline const QColor PopupBodyTop(0xE7, 0xE8, 0x81);
inline const QColor PopupBodyBottom(0xE7, 0xE7, 0xAE);
inline const QColor PopupTitle(0x00, 0x00, 0x80);
inline const QColor PopupBorder(0x60, 0x78, 0x40);
} // namespace Colors

enum class IconId {
	AppLogo,
	AppLogoLarge,
	OnlineFilter,
	GroupsToggle,
	SoundToggle,
	SoundMuted,
	PrivacyList,
	History,
	Preferences,
	Search,
	AddContact,
	AboutOrMenu,
	PrivacyEyeNormal,
	PrivacyEyeGhost,
	GroupExpanded,
	GroupCollapsed,
	IncomingMessage,
	OutgoingMessage,
	TabClose,
	UserInfo,
	ModeToggle,
	CompactToggle,
	Smiley,
	Quote,
	ClearChat,
	SaveChat,
	CloseBtn,
	SendBtn,
	StatusOnline,
	StatusFreeForChat,
	StatusAway,
	StatusNA,
	StatusOccupied,
	StatusDND,
	StatusInvisible,
	StatusInvisibleAll,
	StatusOffline,
	DetailsSummary,
	DetailsGeneral,
	DetailsHome,
	DetailsWork,
	DetailsPersonal,
	DetailsAdditional,
	DetailsUnique,
};

// Optional external skin directory (e.g. extracted QIP 2005 skin PNGs).
// If not set or missing, crisp procedural pixel-art icons are generated automatically.
void setSkinAssetsDir(const QString &skinDir, const QString &protoDir = QString());

[[nodiscard]] QFont uiFont(int pointSize = 8, bool bold = false);
[[nodiscard]] QFont contactListFont(bool bold = false);
[[nodiscard]] QPixmap iconPixmap(IconId id, int size = 16);
[[nodiscard]] QIcon icon(IconId id, int size = 16);
[[nodiscard]] QIcon appWindowIcon();
[[nodiscard]] IconId statusIconId(OnlineStatus status);
[[nodiscard]] QString statusLabelRu(OnlineStatus status);
[[nodiscard]] QString popupMenuStyleSheet();

// Force classic Light theme & Windows 10/11 light titlebar (ignores OS Dark Mode)
void applyLightAppTheme();
void forceLightTitleBar(class QWidget *window);

} // namespace Gram2k::Theme
