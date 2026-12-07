#include "nostalgy/ui/popup_toast.h"

#include "nostalgy/ui/theme.h"

#include <QtCore/QTimer>
#include <QtGui/QGuiApplication>
#include <QtGui/QLinearGradient>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtGui/QScreen>

namespace Nostalgy {

PopupToast::PopupToast(QWidget *parent)
: QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus) {
	setFixedSize(182, 162);
	setAttribute(Qt::WA_ShowWithoutActivating, true);
	setCursor(Qt::PointingHandCursor);

	_hideTimer = new QTimer(this);
	_hideTimer->setSingleShot(true);
	_hideTimer->setInterval(5000);
	connect(_hideTimer, &QTimer::timeout, this, &QWidget::hide);
}

void PopupToast::setNotificationContent(const ChatKey &chat, const QString &senderName, const QString &text) {
	_chat = chat;
	_senderName = senderName;
	_text = text;
	update();
}

void PopupToast::showNotification(const ChatKey &chat, const QString &senderName, const QString &text, bool autoHide) {
	setNotificationContent(chat, senderName, text);

	if (const auto *screen = QGuiApplication::primaryScreen()) {
		const QRect avail = screen->availableGeometry();
		move(avail.right() - width() - 10, avail.bottom() - height() - 10);
	}
	show();
	if (autoHide) {
		_hideTimer->start();
	} else {
		_hideTimer->stop();
	}
}

void PopupToast::paintEvent(QPaintEvent *) {
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, false);

	const QRect r = rect().adjusted(0, 0, -1, -1);
	const QRect hdrRect(1, 1, width() - 2, 24);
	const QRect bodyRect(1, 25, width() - 2, height() - 26);

	QLinearGradient hdrGrad(0, hdrRect.top(), 0, hdrRect.bottom());
	hdrGrad.setColorAt(0.0, Theme::Colors::PopupHeaderTop);
	hdrGrad.setColorAt(1.0, Theme::Colors::PopupHeaderBottom);
	p.fillRect(hdrRect, hdrGrad);

	QLinearGradient bodyGrad(0, bodyRect.top(), 0, bodyRect.bottom());
	bodyGrad.setColorAt(0.0, Theme::Colors::PopupBodyTop);
	bodyGrad.setColorAt(1.0, Theme::Colors::PopupBodyBottom);
	p.fillRect(bodyRect, bodyGrad);

	// Outer subtle border
	p.setPen(Theme::Colors::PopupBorder);
	p.setBrush(Qt::NoBrush);
	p.drawRect(r);

	// Header icon + bold navy title
	const QPixmap iconPm = Theme::iconPixmap(Theme::IconId::IncomingMessage, 16);
	p.drawPixmap(6, 5, iconPm);

	p.setPen(Theme::Colors::PopupTitle);
	p.setFont(Theme::uiFont(9, true));
	const QString elidedTitle = p.fontMetrics().elidedText(_senderName, Qt::ElideRight, width() - 32);
	p.drawText(QRect(26, 2, width() - 30, 22), Qt::AlignVCenter | Qt::AlignLeft, elidedTitle);

	// Body message text
	p.setPen(QColor(0x00, 0x00, 0x00));
	p.setFont(Theme::uiFont(8, false));
	p.drawText(bodyRect.adjusted(7, 4, -7, -6), Qt::AlignTop | Qt::AlignLeft | Qt::TextWordWrap, _text);
}

void PopupToast::mousePressEvent(QMouseEvent *event) {
	if (event->button() == Qt::LeftButton) {
		hide();
		Q_EMIT clicked(_chat);
	} else if (event->button() == Qt::RightButton) {
		hide();
	}
}

} // namespace Nostalgy
