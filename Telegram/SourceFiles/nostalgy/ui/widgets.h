#pragma once

#include <QtWidgets/QPushButton>
#include <QtWidgets/QToolButton>

namespace Nostalgy {

// QIP 2005 flat toolbar button (22x22) with light-blue checked/hover highlight
class QipToolButton : public QToolButton {
	Q_OBJECT

public:
	explicit QipToolButton(QWidget *parent = nullptr);

protected:
	void paintEvent(QPaintEvent *event) override;
};

// QIP 2005/2010 bottom glossy pale-blue rounded bar button (Main Menu / Status / Add / Privacy)
class QipBarButton : public QPushButton {
	Q_OBJECT

public:
	explicit QipBarButton(QWidget *parent = nullptr);

protected:
	void paintEvent(QPaintEvent *event) override;
};

// Classic rounded grey action button (Закрыть / Отправить / OK / Сохранить)
class QipActionButton : public QPushButton {
	Q_OBJECT

public:
	explicit QipActionButton(const QString &text = QString(), QWidget *parent = nullptr);

protected:
	void paintEvent(QPaintEvent *event) override;
};

// Classic QIP 2005 floating scroll-to-bottom button (bottom-right overlay in chat/history)
class QipScrollDownButton : public QToolButton {
	Q_OBJECT

public:
	explicit QipScrollDownButton(QWidget *parent = nullptr);

protected:
	void paintEvent(QPaintEvent *event) override;
};

} // namespace Nostalgy
