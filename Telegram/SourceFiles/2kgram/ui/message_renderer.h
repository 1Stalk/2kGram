#pragma once

#include "2kgram/model/types.h"

#include <QtCore/QHash>
#include <QtCore/QSet>
#include <QtCore/QString>
#include <QtCore/QUrl>
#include <functional>

class QTextDocument;

namespace Gram2k {

class IShellBackend;
class SmileyManager;

namespace MessageRenderer {

struct ParsedMarkdown {
	QString text;
	QVector<MessageEntity> entities;
};

// Parses Telegram-style Markdown (`inline code`, ```lang\nblock\n```, ```\nblock\n```,
// **bold**, __italic__, ~~strike~~, ||spoiler||, [label](url)) into plain text + entities.
[[nodiscard]] ParsedMarkdown parseMarkdown(const QString &input);

// Transforms only text outside backtick code/pre fences (e.g. for ASCII smiley conversion on send).
[[nodiscard]] QString transformOutsideCode(
	const QString &input,
	const std::function<QString(const QString &)> &transformFn);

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

// Extracts raw text to copy for a gram2k://copy/<msgId>/<entityIndex> anchor, or empty string.
[[nodiscard]] QString resolveCopySnippet(
	const QUrl &url,
	const QHash<MessageKey, MessageItem> &messages);

// Handles gram2k://copy/<msgId>/<idx>, gram2k://media/<id>, gram2k://voice/<id>, and external links.
void handleAnchorClick(
	const QUrl &url,
	IShellBackend *backend,
	const ChatKey &chat,
	const QHash<MessageKey, MessageItem> *messages = nullptr,
	const std::function<void(const QString &)> &onCopied = {});

} // namespace MessageRenderer
} // namespace Gram2k
