#pragma once

#include "nostalgy/model/types.h"

#include <QtCore/QSet>
#include <QtCore/QString>
#include <QtCore/QUrl>

class QTextDocument;

namespace Nostalgy {

class IShellBackend;
class SmileyManager;

namespace MessageRenderer {

// Renders a MessageItem into classic QIP 2005 HTML and registers any thumbnail/placeholder/smiley
// image resources on `doc` with exact pre-reserved dimensions (Zero Layout Shift).
[[nodiscard]] QString renderMessageHtml(
	QTextDocument *doc,
	const MessageItem &msg,
	bool withDivider = false,
	bool highlighted = false,
	const SmileyManager *smilies = nullptr,
	bool renderUnicodeAsKolobok = true,
	QSet<QString> *usedSmileyIdsOut = nullptr);

// Updates a rendered voice message's play/pause label and progress in-place inside `doc`
// without clearing HTML, losing text selection, or moving the viewport scroll position.
bool updateVoiceLabelInPlace(
	QTextDocument *doc,
	MessageKey msgId,
	const QString &title,
	const QString &meta,
	bool playing,
	const QString &progressText);

// Handles nostalgy://media/<id>, nostalgy://voice/<id>, and external http(s)/tg links.
void handleAnchorClick(const QUrl &url, IShellBackend *backend, const ChatKey &chat);

} // namespace MessageRenderer
} // namespace Nostalgy
