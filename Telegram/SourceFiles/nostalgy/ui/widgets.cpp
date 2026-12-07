#include "nostalgy/ui/widgets.h"

#include "nostalgy/ui/theme.h"

#include <QtGui/QLinearGradient>
#include <QtGui/QPainter>
#include <QtGui/QPolygon>

namespace Nostalgy {

QipToolButton::QipToolButton(QWidget *parent)
: QToolButton(parent) {
	setFixedSize(23, 23);
	setIconSize(QSize(16, 16));
	setAutoRaise(true);
	setCursor(Qt::ArrowCursor);
}

void QipToolButton::paintEvent(QPaintEvent *) {
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, false);
	const QRect r = rect().adjusted(0, 0, -1, -1);

	const bool hovered = underMouse() && isEnabled();
	const bool pressed = isDown();
	const bool checked = isChecked();

	if (pressed) {
		p.setPen(Theme::Colors::FocusBorder);
		p.setBrush(QColor(0xC2, 0xE0, 0xFF));
		p.drawRoundedRect(r, 2, 2);
	} else if (checked) {
		p.setPen(Theme::Colors::ToolCheckedBorder);
		p.setBrush(Theme::Colors::ToolCheckedFill);
		p.drawRoundedRect(r, 2, 2);
	} else if (hovered) {
		p.setPen(Theme::Colors::ToolHoverBorder);
		p.setBrush(Theme::Colors::ToolHoverFill);
		p.drawRoundedRect(r, 2, 2);
	}

	const QPixmap pm = icon().pixmap(iconSize());
	if (!pm.isNull()) {
		const int off = pressed ? 1 : 0;
		const int x = (width() - pm.width()) / 2 + off;
		const int y = (height() - pm.height()) / 2 + off;
		p.drawPixmap(x, y, pm);
	}
}

QipBarButton::QipBarButton(QWidget *parent)
: QPushButton(parent) {
	setFixedHeight(23);
	setIconSize(QSize(16, 16));
	setFont(Theme::uiFont(8, false));
}

void QipBarButton::paintEvent(QPaintEvent *) {
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, false);
	const QRect r = rect().adjusted(0, 0, -1, -1);

	const bool hovered = underMouse() && isEnabled();
	const bool pressed = isDown();

	QLinearGradient grad(0, r.top(), 0, r.bottom());
	if (pressed) {
		grad.setColorAt(0.0, QColor(0xC0, 0xDC, 0xF8));
		grad.setColorAt(1.0, QColor(0xE2, 0xF0, 0xFF));
	} else if (hovered) {
		grad.setColorAt(0.0, QColor(0xFB, 0xFD, 0xFF));
		grad.setColorAt(1.0, QColor(0xCE, 0xE7, 0xFF));
	} else {
		grad.setColorAt(0.0, Theme::Colors::BarBtnTop);
		grad.setColorAt(1.0, Theme::Colors::BarBtnBottom);
	}

	p.setPen(pressed ? Theme::Colors::FocusBorder : (hovered ? QColor(0x7D, 0xA2, 0xCE) : Theme::Colors::BarBtnBorder));
	p.setBrush(grad);
	p.drawRoundedRect(r, 2, 2);

	// Inner top highlight
	p.setPen(QColor(255, 255, 255, 180));
	p.drawLine(r.left() + 2, r.top() + 1, r.right() - 2, r.top() + 1);

	const QPixmap pm = icon().pixmap(iconSize());
	const QString label = text();
	const int off = pressed ? 1 : 0;

	p.setPen(QColor(0x00, 0x00, 0x00));
	p.setFont(font());

	if (!pm.isNull() && !label.isEmpty()) {
		const int textW = fontMetrics().horizontalAdvance(label);
		const int totalW = pm.width() + 5 + textW;
		const int startX = (width() - totalW) / 2 + off;
		p.drawPixmap(startX, (height() - pm.height()) / 2 + off, pm);
		p.drawText(QRect(startX + pm.width() + 5, off, textW + 4, height()), Qt::AlignVCenter | Qt::AlignLeft, label);
	} else if (!pm.isNull()) {
		p.drawPixmap((width() - pm.width()) / 2 + off, (height() - pm.height()) / 2 + off, pm);
	} else if (!label.isEmpty()) {
		p.drawText(r.translated(off, off), Qt::AlignCenter, label);
	}
}

QipActionButton::QipActionButton(const QString &text, QWidget *parent)
: QPushButton(text, parent) {
	setFixedHeight(24);
	setIconSize(QSize(16, 16));
	setFont(Theme::uiFont(8, false));
}

void QipActionButton::paintEvent(QPaintEvent *) {
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, false);
	const QRect r = rect().adjusted(0, 0, -1, -1);

	const bool hovered = underMouse() && isEnabled();
	const bool pressed = isDown();

	QLinearGradient grad(0, r.top(), 0, r.bottom());
	if (pressed) {
		grad.setColorAt(0.0, QColor(0xDC, 0xE6, 0xF4));
		grad.setColorAt(1.0, QColor(0xF0, 0xF5, 0xFC));
	} else if (hovered) {
		grad.setColorAt(0.0, QColor(0xFF, 0xFF, 0xFF));
		grad.setColorAt(1.0, QColor(0xDC, 0xEC, 0xFF));
	} else {
		grad.setColorAt(0.0, QColor(0xFC, 0xFC, 0xFC));
		grad.setColorAt(1.0, QColor(0xE6, 0xE6, 0xE6));
	}

	p.setPen(pressed ? Theme::Colors::FocusBorder : (hovered ? QColor(0x56, 0x9D, 0xE5) : QColor(0xA8, 0xA8, 0xA8)));
	p.setBrush(grad);
	p.drawRoundedRect(r, 3, 3);

	const QPixmap pm = icon().pixmap(iconSize());
	const QString label = text();
	const int off = pressed ? 1 : 0;

	p.setPen(QColor(0x00, 0x00, 0x00));
	p.setFont(font());

	if (!pm.isNull() && !label.isEmpty()) {
		const int textW = fontMetrics().horizontalAdvance(label);
		const int totalW = pm.width() + 5 + textW;
		const int startX = (width() - totalW) / 2 + off;
		p.drawPixmap(startX, (height() - pm.height()) / 2 + off, pm);
		p.drawText(QRect(startX + pm.width() + 5, off, textW + 4, height()), Qt::AlignVCenter | Qt::AlignLeft, label);
	} else if (!pm.isNull()) {
		p.drawPixmap((width() - pm.width()) / 2 + off, (height() - pm.height()) / 2 + off, pm);
	} else {
		p.drawText(r.translated(off, off), Qt::AlignCenter, label);
	}
}

QipScrollDownButton::QipScrollDownButton(QWidget *parent)
: QToolButton(parent) {
	setFixedSize(26, 26);
	setCursor(Qt::PointingHandCursor);
	setToolTip(QStringLiteral("К последним сообщениям"));
	setAutoRaise(false);
}

void QipScrollDownButton::paintEvent(QPaintEvent *) {
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, true);
	const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -1.5, -1.5);

	const bool hovered = underMouse() && isEnabled();
	const bool pressed = isDown();

	// Subtle drop shadow
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(0x1E, 0x4A, 0x7A, 48));
	p.drawRoundedRect(r.translated(1.0, 1.0), 4.0, 4.0);

	QLinearGradient grad(0, r.top(), 0, r.bottom());
	if (pressed) {
		grad.setColorAt(0.0, QColor(0xB8, 0xD8, 0xF8));
		grad.setColorAt(1.0, QColor(0xDF, 0xEE, 0xFF));
	} else if (hovered) {
		grad.setColorAt(0.0, QColor(0xFF, 0xFF, 0xFF));
		grad.setColorAt(1.0, QColor(0xC2, 0xE0, 0xFF));
	} else {
		grad.setColorAt(0.0, QColor(0xFA, 0xFD, 0xFF));
		grad.setColorAt(1.0, QColor(0xD2, 0xE6, 0xFA));
	}

	p.setPen(QPen(pressed ? Theme::Colors::FocusBorder : (hovered ? QColor(0x35, 0x7E, 0xC9) : QColor(0x7D, 0xA2, 0xCE)), 1.0));
	p.setBrush(grad);
	p.drawRoundedRect(r, 4.0, 4.0);

	// Crisp QIP-blue downward arrow (stem + chevron)
	const int off = pressed ? 1 : 0;
	const int cx = width() / 2 + off;
	const int cy = height() / 2 + off;
	p.setRenderHint(QPainter::Antialiasing, false);
	p.setPen(QPen(QColor(0x00, 0x46, 0x90), 2.0));
	p.drawLine(cx, cy - 5, cx, cy + 3);

	p.setRenderHint(QPainter::Antialiasing, true);
	p.setPen(Qt::NoPen);
	p.setBrush(QColor(0x00, 0x46, 0x90));
	QPolygon arrowHead;
	arrowHead << QPoint(cx - 5, cy + 1)
			  << QPoint(cx + 5, cy + 1)
			  << QPoint(cx, cy + 7);
	p.drawPolygon(arrowHead);
}

} // namespace Nostalgy
