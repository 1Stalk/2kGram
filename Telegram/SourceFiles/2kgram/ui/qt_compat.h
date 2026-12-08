#pragma once

#include <QtCore/QtGlobal>
#include <QtGui/QMouseEvent>

namespace Gram2k::QtCompat {

inline QPoint globalPos(const QMouseEvent *event) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
	return event->globalPosition().toPoint();
#else
	return event->globalPos();
#endif
}

} // namespace Gram2k::QtCompat
