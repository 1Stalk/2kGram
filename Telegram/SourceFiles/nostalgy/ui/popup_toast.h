#pragma once

#include "nostalgy/model/types.h"

#include <QtWidgets/QWidget>

class QTimer;

namespace Nostalgy {

// Classic QIP 2005/2010 popup toast (TFRMFADE: 182x162, lime header + pale-yellow body)
class PopupToast : public QWidget {
	Q_OBJECT

public:
	explicit PopupToast(QWidget *parent = nullptr);

	void showNotification(const ChatKey &chat, const QString &senderName, const QString &text, bool autoHide = true);
	void setNotificationContent(const ChatKey &chat, const QString &senderName, const QString &text);

Q_SIGNALS:
	void clicked(const ChatKey &chat);

protected:
	void paintEvent(QPaintEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;

private:
	ChatKey _chat;
	QString _senderName;
	QString _text;
	QTimer *_hideTimer = nullptr;
};

} // namespace Nostalgy
