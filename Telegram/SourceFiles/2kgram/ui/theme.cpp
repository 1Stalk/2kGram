#include "2kgram/ui/theme.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QHash>
#include <QtGui/QGuiApplication>
#include <QtGui/QPainter>
#include <QtGui/QPalette>
#include <QtGui/QPolygon>
#include <QtGui/QStyleHints>
#include <QtWidgets/QApplication>
#include <QtWidgets/QStyleFactory>
#include <QtWidgets/QWidget>

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Gram2k::Theme {
namespace {

QString gSkinDir;
QString gProtoDir;
QHash<int, QPixmap> gPixmapCache;
QIcon gWindowIconCache;
bool gWindowIconCached = false;

// Maps semantic IconId to QIP 2005 graph.dll resource ID (res_XXXX.png)
int skinResourceNumber(IconId id) {
	switch (id) {
	case IconId::AppLogo: return 3;
	case IconId::AppLogoLarge: return 149;
	case IconId::OnlineFilter: return 26;
	case IconId::GroupsToggle: return 28;
	case IconId::SoundToggle: return 30;
	case IconId::SoundMuted: return 31;
	case IconId::PrivacyList: return 32;
	case IconId::History: return 33;
	case IconId::Preferences: return 34;
	case IconId::Search: return 23;
	case IconId::AddContact: return 22;
	case IconId::AboutOrMenu: return 25;
	case IconId::PrivacyEyeNormal: return 52;
	case IconId::PrivacyEyeGhost: return 51;
	case IconId::GroupExpanded: return 62;
	case IconId::GroupCollapsed: return 61;
	case IconId::IncomingMessage: return 76;
	case IconId::OutgoingMessage: return 88;
	case IconId::TabClose: return 107;
	case IconId::UserInfo: return 35;
	case IconId::ModeToggle: return 106;
	case IconId::CompactToggle: return 104;
	case IconId::Smiley: return 100;
	case IconId::Quote: return 95;
	case IconId::ClearChat: return 96;
	case IconId::SaveChat: return 103;
	case IconId::CloseBtn: return 105;
	case IconId::SendBtn: return 87;
	case IconId::StatusOnline: return 36;
	case IconId::StatusFreeForChat: return 37;
	case IconId::StatusAway: return 38;
	case IconId::StatusNA: return 39;
	case IconId::StatusOccupied: return 40;
	case IconId::StatusDND: return 41;
	case IconId::StatusInvisible: return 42;
	case IconId::StatusInvisibleAll: return 49;
	case IconId::StatusOffline: return 48;
	case IconId::DetailsSummary: return 143;
	case IconId::DetailsGeneral: return 14;
	case IconId::DetailsHome: return 145;
	case IconId::DetailsWork: return 146;
	case IconId::DetailsPersonal: return 147;
	case IconId::DetailsAdditional: return 148;
	case IconId::DetailsUnique: return 132;
	}
	return 0;
}

QPixmap drawProceduralIcon(IconId id, int size) {
	QPixmap pix(size, size);
	pix.fill(Qt::transparent);
	QPainter p(&pix);
	p.setRenderHint(QPainter::Antialiasing, false);

	const auto drawOrb = [&](const QColor &fill, const QColor &badge = QColor(), const QString &txt = QString()) {
		p.setPen(QColor(0x28, 0x58, 0x20));
		p.setBrush(fill);
		p.drawEllipse(2, 2, size - 5, size - 5);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(255, 255, 255, 130));
		p.drawEllipse(4, 4, size / 3, size / 4);
		if (badge.isValid()) {
			p.setPen(QColor(0x30, 0x30, 0x30));
			p.setBrush(badge);
			p.drawRect(size - 8, size - 8, 7, 7);
		}
		if (!txt.isEmpty()) {
			p.setPen(QColor(0xA0, 0x00, 0x00));
			p.setFont(QFont(QStringLiteral("Tahoma"), 6, QFont::Bold));
			p.drawText(QRect(0, 0, size, size), Qt::AlignCenter, txt);
		}
	};

	switch (id) {
	case IconId::GroupExpanded: {
		QPolygon tri;
		tri << QPoint(3, 5) << QPoint(12, 5) << QPoint(7, 11);
		p.setPen(QColor(0x1E, 0x5B, 0x99));
		p.setBrush(QColor(0x88, 0xC8, 0xF8));
		p.drawPolygon(tri);
		return pix;
	}
	case IconId::GroupCollapsed: {
		QPolygon tri;
		tri << QPoint(5, 3) << QPoint(11, 7) << QPoint(5, 12);
		p.setPen(QColor(0x1E, 0x5B, 0x99));
		p.setBrush(QColor(0x88, 0xC8, 0xF8));
		p.drawPolygon(tri);
		return pix;
	}
	case IconId::TabClose:
	case IconId::CloseBtn: {
		p.setPen(QColor(0xA8, 0x20, 0x20));
		p.setBrush(QColor(0xE8, 0x48, 0x38));
		p.drawRect(2, 2, size - 5, size - 5);
		p.setPen(QPen(Qt::white, 2));
		p.drawLine(5, 5, size - 6, size - 6);
		p.drawLine(size - 6, 5, 5, size - 6);
		return pix;
	}
	case IconId::IncomingMessage:
	case IconId::OutgoingMessage:
	case IconId::SendBtn: {
		const bool out = (id == IconId::OutgoingMessage || id == IconId::SendBtn);
		p.setPen(QColor(0x55, 0x55, 0x20));
		p.setBrush(out ? QColor(0xC8, 0xF0, 0xB8) : QColor(0xF6, 0xEE, 0x8A));
		p.drawRect(1, 3, size - 3, size - 6);
		p.setPen(QColor(0x60, 0x60, 0x60));
		p.drawLine(3, 6, size - 4, 6);
		p.drawLine(3, 9, size - 6, 9);
		return pix;
	}
	case IconId::StatusOnline:
		drawOrb(QColor(0x32, 0xC8, 0x32));
		return pix;
	case IconId::StatusFreeForChat:
		drawOrb(QColor(0x48, 0xE0, 0x48), QColor(0xFF, 0xE0, 0x40));
		return pix;
	case IconId::StatusAway:
		drawOrb(QColor(0x40, 0xC8, 0x40), QColor(0xFF, 0xFF, 0xFF));
		return pix;
	case IconId::StatusNA:
		drawOrb(QColor(0x50, 0xC0, 0x50), QColor(0xFF, 0xFF, 0xFF), QStringLiteral("NA"));
		return pix;
	case IconId::StatusOccupied:
	case IconId::StatusDND:
		drawOrb(QColor(0x38, 0xB8, 0x38), QColor(0xE0, 0x20, 0x20));
		return pix;
	case IconId::StatusInvisible:
	case IconId::StatusInvisibleAll:
		drawOrb(QColor(0x90, 0xA0, 0xB0), QColor(0x20, 0x20, 0x20));
		return pix;
	case IconId::StatusOffline:
		drawOrb(QColor(0xC8, 0x30, 0x30));
		return pix;
	case IconId::PrivacyEyeNormal:
	case IconId::PrivacyEyeGhost: {
		p.setPen(QColor(0x40, 0x40, 0x40));
		p.setBrush(id == IconId::PrivacyEyeGhost ? QColor(0xC8, 0xD8, 0xF0) : QColor(0xFF, 0xF6, 0xC8));
		p.drawEllipse(1, 4, size - 3, size - 8);
		p.setBrush(id == IconId::PrivacyEyeGhost ? QColor(0x30, 0x40, 0x80) : QColor(0x20, 0x80, 0x20));
		p.drawEllipse(size / 2 - 2, size / 2 - 2, 5, 5);
		return pix;
	}
	default:
		drawOrb(QColor(0x88, 0xB8, 0xE8));
		return pix;
	}
}

} // namespace

void setSkinAssetsDir(const QString &skinDir, const QString &protoDir) {
	gSkinDir = skinDir;
	gProtoDir = protoDir;
	gPixmapCache.clear();
	gWindowIconCache = QIcon();
	gWindowIconCached = false;
}

QFont uiFont(int pointSize, bool bold) {
	QFont f(QStringLiteral("Tahoma"), pointSize);
	f.setBold(bold);
	return f;
}

QFont contactListFont(bool bold) {
	QFont f(QStringLiteral("Tahoma"), 8);
	f.setBold(bold);
	return f;
}

QPixmap iconPixmap(IconId id, int size) {
	const int cacheKey = (static_cast<int>(id) << 8) | (size & 0xFF);
	if (auto it = gPixmapCache.find(cacheKey); it != gPixmapCache.end()) {
		return it.value();
	}

	QPixmap loaded;
	const int resNum = skinResourceNumber(id);
	if (resNum > 0 && !gSkinDir.isEmpty()) {
		const QString path = QDir(gSkinDir).filePath(
			QStringLiteral("res_%1.png").arg(resNum, 4, 10, QLatin1Char('0')));
		if (QFile::exists(path)) {
			loaded.load(path);
		}
	}

	if (loaded.isNull()) {
		loaded = drawProceduralIcon(id, size);
	} else if (loaded.width() != size || loaded.height() != size) {
		loaded = loaded.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
	}

	gPixmapCache.insert(cacheKey, loaded);
	return loaded;
}

QIcon icon(IconId id, int size) {
	return QIcon(iconPixmap(id, size));
}

QIcon appWindowIcon() {
	if (gWindowIconCached) {
		return gWindowIconCache;
	}
	static const QIcon baseAppIcon = []() -> QIcon {
		QIcon ico(QStringLiteral(":/gui/art/2kgram_icon256.ico"));
		if (!ico.isNull() && !ico.availableSizes().isEmpty()) {
			return ico;
		}
		QPixmap pm(QStringLiteral(":/gui/art/2kgram_icon256.png"));
		if (!pm.isNull()) {
			return QIcon(pm);
		}
		return QIcon();
	}();
	static const QImage baseAppImg = []() -> QImage {
		QImage img(QStringLiteral(":/gui/art/2kgram_icon256.png"));
		if (!img.isNull()) {
			return img;
		}
		if (!baseAppIcon.isNull()) {
			return baseAppIcon.pixmap(256, 256).toImage();
		}
		return QImage();
	}();

	QImage qipSmallImg;
	QImage qipLargeImg;
	if (!gSkinDir.isEmpty()) {
		const QString pSmall = QDir(gSkinDir).filePath(QStringLiteral("res_0003.png"));
		if (QFile::exists(pSmall)) {
			qipSmallImg.load(pSmall);
		}
		const QString pLarge = QDir(gSkinDir).filePath(QStringLiteral("res_0149.png"));
		if (QFile::exists(pLarge)) {
			qipLargeImg.load(pLarge);
		}
	}

	QIcon result;
	if (!qipSmallImg.isNull() || !qipLargeImg.isNull()) {
		int smallDim = 16;
		int bigDim = 32;
#ifdef Q_OS_WIN
		smallDim = qMax(16, GetSystemMetrics(SM_CXSMICON));
		bigDim = qMax(32, GetSystemMetrics(SM_CXICON));
#endif
		// Use QIP skin icon for the small top-left window titlebar icon (WM_SETICON ICON_SMALL)
		const QImage &srcSmall = (smallDim <= 16 && !qipSmallImg.isNull())
			? qipSmallImg
			: (!qipLargeImg.isNull() ? qipLargeImg : qipSmallImg);
		QImage scaledSmall = (srcSmall.size() == QSize(smallDim, smallDim))
			? srcSmall
			: srcSmall.scaled(smallDim, smallDim, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		scaledSmall.setDevicePixelRatio(1.0);
		result.addPixmap(QPixmap::fromImage(scaledSmall));

		// Keep 2kGram app icon for large sizes (bottom Windows taskbar ICON_BIG & Alt+Tab)
		if (!baseAppImg.isNull()) {
			const int bigSizes[] = { bigDim, 48, 64, 128, 256 };
			for (int sz : bigSizes) {
				if (sz <= smallDim) continue;
				QImage scaledBig = baseAppImg.scaled(sz, sz, Qt::KeepAspectRatio, Qt::SmoothTransformation);
				scaledBig.setDevicePixelRatio(1.0);
				result.addPixmap(QPixmap::fromImage(scaledBig));
			}
		} else if (!qipLargeImg.isNull()) {
			result.addPixmap(QPixmap::fromImage(qipLargeImg));
		}
	} else if (!baseAppIcon.isNull()) {
		result = baseAppIcon;
	} else {
		result = icon(IconId::AppLogo, 32);
	}

	gWindowIconCache = result;
	gWindowIconCached = true;
	return gWindowIconCache;
}

IconId statusIconId(OnlineStatus status) {
	switch (status) {
	case OnlineStatus::FreeForChat: return IconId::StatusFreeForChat;
	case OnlineStatus::Online: return IconId::StatusOnline;
	case OnlineStatus::Away: return IconId::StatusAway;
	case OnlineStatus::NotAvailable: return IconId::StatusNA;
	case OnlineStatus::Occupied: return IconId::StatusOccupied;
	case OnlineStatus::DoNotDisturb: return IconId::StatusDND;
	case OnlineStatus::Invisible: return IconId::StatusInvisible;
	case OnlineStatus::InvisibleForAll: return IconId::StatusInvisibleAll;
	case OnlineStatus::Offline: return IconId::StatusOffline;
	}
	return IconId::StatusOffline;
}

QString statusLabelRu(OnlineStatus status) {
	switch (status) {
	case OnlineStatus::FreeForChat: return QStringLiteral("Готов поболтать");
	case OnlineStatus::Online: return QStringLiteral("В сети");
	case OnlineStatus::Away: return QStringLiteral("Отошёл");
	case OnlineStatus::NotAvailable: return QStringLiteral("Недоступен");
	case OnlineStatus::Occupied: return QStringLiteral("Занят");
	case OnlineStatus::DoNotDisturb: return QStringLiteral("Не беспокоить");
	case OnlineStatus::Invisible: return QStringLiteral("Невидимый (Ghost)");
	case OnlineStatus::InvisibleForAll: return QStringLiteral("Невидимый для всех");
	case OnlineStatus::Offline: return QStringLiteral("Не в сети");
	}
	return QStringLiteral("Не в сети");
}

QString popupMenuStyleSheet() {
	return QStringLiteral(
		"QMenu {"
		"  background-color: #F4F4F4;"
		"  color: #000000;"
		"  border: 1px solid #808080;"
		"  padding: 2px;"
		"  font-family: 'Tahoma';"
		"  font-size: 8pt;"
		"}"
		"QMenu::item {"
		"  padding: 3px 20px 3px 24px;"
		"  border: 1px solid transparent;"
		"}"
		"QMenu::item:selected {"
		"  background-color: #D8ECFF;"
		"  border: 1px solid #7DA2CE;"
		"  color: #000000;"
		"}"
		"QMenu::separator {"
		"  height: 1px;"
		"  background: #C8C8C8;"
		"  margin: 3px 4px;"
		"}"
		"QMenu::icon { left: 4px; }"
	);
}

void applyLightAppTheme() {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
	if (auto *hints = QGuiApplication::styleHints()) {
		hints->setColorScheme(Qt::ColorScheme::Light);
	}
#endif
	if (auto *style = QStyleFactory::create(QStringLiteral("windowsvista"))) {
		QApplication::setStyle(style);
	} else if (auto *fallback = QStyleFactory::create(QStringLiteral("Windows"))) {
		QApplication::setStyle(fallback);
	}

	QPalette pal;
	pal.setColor(QPalette::Window, QColor(0xF0, 0xF0, 0xF0));
	pal.setColor(QPalette::WindowText, QColor(0x00, 0x00, 0x00));
	pal.setColor(QPalette::Base, QColor(0xFF, 0xFF, 0xFF));
	pal.setColor(QPalette::AlternateBase, QColor(0xF5, 0xF8, 0xFC));
	pal.setColor(QPalette::ToolTipBase, QColor(0xFF, 0xFF, 0xE1));
	pal.setColor(QPalette::ToolTipText, QColor(0x00, 0x00, 0x00));
	pal.setColor(QPalette::Text, QColor(0x00, 0x00, 0x00));
	pal.setColor(QPalette::Button, QColor(0xF0, 0xF0, 0xF0));
	pal.setColor(QPalette::ButtonText, QColor(0x00, 0x00, 0x00));
	pal.setColor(QPalette::BrightText, QColor(0xFF, 0x00, 0x00));
	pal.setColor(QPalette::Highlight, QColor(0x35, 0x7E, 0xC9));
	pal.setColor(QPalette::HighlightedText, QColor(0xFF, 0xFF, 0xFF));
	pal.setColor(QPalette::Disabled, QPalette::Text, QColor(0x80, 0x80, 0x80));
	pal.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x80, 0x80, 0x80));
	QApplication::setPalette(pal);
}

void forceLightTitleBar(QWidget *window) {
	if (!window) return;
#ifdef Q_OS_WIN
	const WId wid = window->winId();
	if (!wid) return;
	using DwmSetWindowAttributeFn = HRESULT (WINAPI *)(HWND, DWORD, LPCVOID, DWORD);
	static DwmSetWindowAttributeFn fn = []() -> DwmSetWindowAttributeFn {
		if (HMODULE mod = LoadLibraryW(L"dwmapi.dll")) {
			return reinterpret_cast<DwmSetWindowAttributeFn>(
				GetProcAddress(mod, "DwmSetWindowAttribute"));
		}
		return nullptr;
	}();
	if (fn) {
		const HWND hwnd = reinterpret_cast<HWND>(wid);
		const BOOL dark = FALSE;
		// 20 = DWMWA_USE_IMMERSIVE_DARK_MODE (Win10 2004+ & Win11)
		// 19 = DWMWA_USE_IMMERSIVE_DARK_MODE_BEFORE_20H1 (Win10 1903/1909)
		fn(hwnd, 20, &dark, sizeof(dark));
		fn(hwnd, 19, &dark, sizeof(dark));
		// 35 = DWMWA_CAPTION_COLOR (Win11): restore standard light system caption
		const DWORD captionColor = 0xFFFFFFFF; // DWMWA_COLOR_DEFAULT
		fn(hwnd, 35, &captionColor, sizeof(captionColor));
	}
#else
	Q_UNUSED(window);
#endif
}

} // namespace Gram2k::Theme
