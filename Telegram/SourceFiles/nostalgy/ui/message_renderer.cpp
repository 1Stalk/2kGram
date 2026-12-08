#include "nostalgy/ui/message_renderer.h"

#include "nostalgy/model/shell_backend.h"
#include "nostalgy/packs/smiley_manager.h"
#include "nostalgy/ui/proxy_confirm_dialog.h"
#include "nostalgy/ui/theme.h"

#include <QtCore/QBuffer>
#include <QtGui/QDesktopServices>
#include <QtGui/QLinearGradient>
#include <QtGui/QPainter>
#include <QtGui/QPolygon>
#include <QtGui/QTextBlock>
#include <QtGui/QTextCursor>
#include <QtGui/QTextDocument>

namespace Nostalgy::MessageRenderer {
namespace {

QString pixmapDataUri(Theme::IconId id, int size = 14) {
	const QPixmap pm = Theme::iconPixmap(id, size);
	QByteArray bytes;
	QBuffer buf(&bytes);
	buf.open(QIODevice::WriteOnly);
	pm.save(&buf, "PNG");
	return QStringLiteral("data:image/png;base64,%1").arg(QString::fromLatin1(bytes.toBase64()));
}

// Draws a lightweight QIP-styled placeholder of exact pre-reserved dimensions
// before even an inline thumbnail arrives, preventing any vertical layout shift.
QImage makePlaceholderThumb(const QSize &size, AttachmentKind kind) {
	const int w = qMax(48, size.width());
	const int h = qMax(48, size.height());
	QImage img(w, h, QImage::Format_ARGB32);
	QPainter p(&img);
	QLinearGradient grad(0, 0, w, h);
	grad.setColorAt(0.0, QColor(0xDE, 0xEC, 0xFA));
	grad.setColorAt(1.0, QColor(0xC4, 0xDC, 0xF4));
	p.fillRect(img.rect(), grad);

	p.setPen(QColor(0x88, 0xA8, 0xC8));
	p.drawRect(img.rect().adjusted(0, 0, -1, -1));

	if (kind == AttachmentKind::Video) {
		p.setRenderHint(QPainter::Antialiasing, true);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(0x1E, 0x4A, 0x7A, 150));
		p.drawEllipse(QPoint(w / 2, h / 2), 14, 14);
		p.setBrush(Qt::white);
		QPolygon tri;
		tri << QPoint(w / 2 - 4, h / 2 - 6)
			<< QPoint(w / 2 - 4, h / 2 + 6)
			<< QPoint(w / 2 + 7, h / 2);
		p.drawPolygon(tri);
	} else {
		p.setPen(QColor(0x3A, 0x62, 0x8A));
		p.setFont(Theme::uiFont(7, false));
		p.drawText(img.rect(), Qt::AlignCenter, QStringLiteral("Загрузка..."));
	}
	return img;
}

} // namespace

QString renderMessageHtml(
		QTextDocument *doc,
		const MessageItem &msg,
		bool withDivider,
		bool highlighted,
		const SmileyManager *smilies,
		bool renderUnicodeAsKolobok,
		QSet<QString> *usedSmileyIdsOut) {
	static const QString inIcon = pixmapDataUri(Theme::IconId::IncomingMessage, 14);
	static const QString outIcon = pixmapDataUri(Theme::IconId::OutgoingMessage, 14);

	const QString hdrColor = msg.outgoing ? QStringLiteral("#0000FF") : QStringLiteral("#FF0000");
	const QString iconUri = msg.outgoing ? outIcon : inIcon;
	const QString timeStr = msg.timestamp.toString(QStringLiteral("HH:mm:ss d/MM/yyyy"));

	QString tags;
	if (msg.isEdited) {
		tags += QStringLiteral(" <span style='color:#666666; font-weight:normal;'>[edited]</span>");
	}
	if (msg.isDeleted) {
		tags += QStringLiteral(" <span style='color:#A80000; font-weight:normal;'>[deleted]</span>");
	}

	QString replyHtml;
	if (!msg.replySender.isEmpty() || !msg.replyPreview.isEmpty()) {
		const QString quoteBody = msg.isQuote
			? QStringLiteral("«%1»").arg(msg.replyPreview.toHtmlEscaped())
			: msg.replyPreview.toHtmlEscaped();
		const QString prefix = msg.replySender.isEmpty()
			? QString()
			: QStringLiteral("<b>%1</b>: ").arg(msg.replySender.toHtmlEscaped());
		replyHtml = QStringLiteral(
			"<table cellspacing='0' cellpadding='2' style='margin-top:2px; margin-bottom:2px; margin-left:2px; background:%1; border-left:2px solid #357EC9;'>"
			"<tr><td style='font-size:7.5pt; color:#004080;'>%2<span style='color:#303030;%3'>%4</span></td></tr>"
			"</table>")
			.arg(
				msg.isQuote ? QStringLiteral("#E6F2FF") : QStringLiteral("#EDF5FF"),
				prefix,
				msg.isQuote ? QStringLiteral(" font-style:italic;") : QString(),
				quoteBody);
	}

	QString attachHtml;
	if (msg.attachmentKind != AttachmentKind::None) {
		QString kindTag;
		QString bg = QStringLiteral("#EEF4FC");
		QString linkHref = QStringLiteral("nostalgy://media/%1").arg(msg.id);
		QString linkColor = QStringLiteral("#004080");
		switch (msg.attachmentKind) {
		case AttachmentKind::Photo:
			kindTag = QStringLiteral("[Фото]");
			bg = QStringLiteral("#EBF5FF");
			break;
		case AttachmentKind::Video:
			kindTag = QStringLiteral("▶ [Видео]");
			bg = QStringLiteral("#EBF2FF");
			break;
		case AttachmentKind::File:
			kindTag = QStringLiteral("[Файл]");
			bg = QStringLiteral("#F4F6FA");
			break;
		case AttachmentKind::Voice:
			kindTag = msg.isVoicePlaying
				? QStringLiteral("|| [Пауза]")
				: QStringLiteral("▶ [Слушать]");
			bg = msg.isVoicePlaying
				? QStringLiteral("#E2F5DE")
				: QStringLiteral("#F0F8EE");
			linkHref = QStringLiteral("nostalgy://voice/%1").arg(msg.id);
			linkColor = QStringLiteral("#005A20");
			break;
		case AttachmentKind::Sticker:
			kindTag = QStringLiteral("[Стикер]");
			bg = QStringLiteral("#FFFBE8");
			break;
		case AttachmentKind::None:
			break;
		}

		QString metaText = msg.attachmentMeta;
		if (msg.attachmentKind == AttachmentKind::Voice && !msg.voiceProgressText.isEmpty()) {
			metaText = msg.voiceProgressText;
		}
		const QString metaStr = metaText.isEmpty()
			? QString()
			: QStringLiteral(" <span style='color:#555555;'>(%1)</span>").arg(metaText.toHtmlEscaped());

		QString thumbBlock;
		const bool wantsThumb = !msg.thumbnail.isNull() || msg.thumbnailSize.isValid();
		if (wantsThumb && doc) {
			const QSize displaySz = msg.thumbnailSize.isValid()
				? msg.thumbnailSize
				: msg.thumbnail.size();
			QImage thumbToShow = !msg.thumbnail.isNull()
				? msg.thumbnail
				: makePlaceholderThumb(displaySz, msg.attachmentKind);
			if (thumbToShow.size() != displaySz && displaySz.isValid()) {
				thumbToShow = thumbToShow.scaled(displaySz, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
			}

			const QString thumbUri = QStringLiteral("nostalgy-thumb://%1").arg(msg.id);
			doc->addResource(QTextDocument::ImageResource, QUrl(thumbUri), thumbToShow);
			thumbBlock = QStringLiteral(
				"<div style='margin-bottom:2px;'>"
				"<a href='%1'><img src='%2' width='%3' height='%4'/></a>"
				"</div>")
				.arg(linkHref, thumbUri)
				.arg(displaySz.width())
				.arg(displaySz.height());
		}

		attachHtml = QStringLiteral(
			"<table cellspacing='0' cellpadding='3' style='margin-top:2px; margin-bottom:2px; background:%1; border:1px solid #B0C8E0;'>"
			"<tr><td style='font-size:8pt; color:%2;'>"
			"%3"
			"<div><a href='%4' style='color:%2; text-decoration:none;'><b>%5</b> %6</a>%7</div>"
			"</td></tr>"
			"</table>")
			.arg(bg, linkColor, thumbBlock, linkHref, kindTag, msg.attachmentTitle.toHtmlEscaped(), metaStr);
	}

	QString reactHtml;
	if (!msg.reactions.isEmpty()) {
		QStringList pills;
		for (const auto &rb : msg.reactions) {
			const QString pillBg = rb.chosen ? QStringLiteral("#D2E8FF") : QStringLiteral("#F0F4F8");
			const QString pillBorder = rb.chosen ? QStringLiteral("#357EC9") : QStringLiteral("#B8C8D8");
			pills.append(QStringLiteral(
				"<span style='background:%1; border:1px solid %2; padding:0px 4px; font-size:7.5pt; color:#004080;'>%3 %4</span>")
				.arg(pillBg, pillBorder, rb.emoji.toHtmlEscaped()).arg(rb.count));
		}
		reactHtml = QStringLiteral("<div style='margin-top:2px;'>%1</div>").arg(pills.join(QStringLiteral(" &nbsp;")));
	}

	const QString escapedSender = msg.senderName.toHtmlEscaped();
	QString bodyInnerHtml;
	if (!msg.text.isEmpty()) {
		if (smilies && smilies->hasPack()) {
			QSet<QString> msgSmileyIds;
			bodyInnerHtml = smilies->renderTextHtml(msg.text, renderUnicodeAsKolobok, &msgSmileyIds);
			if (!msgSmileyIds.isEmpty()) {
				smilies->registerResources(doc, msgSmileyIds);
				if (usedSmileyIdsOut) {
					usedSmileyIdsOut->unite(msgSmileyIds);
				}
			}
		} else {
			bodyInnerHtml = msg.text.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br/>"));
		}
	}
	const QString textStyle = msg.isDeleted
		? QStringLiteral(" style='color:#666666; text-decoration:line-through;'")
		: QStringLiteral(" style='color:#000000;'");

	const QString bodyHtml = bodyInnerHtml.isEmpty()
		? QString()
		: QStringLiteral("<div style='margin-top:1px;'><span%1>%2</span></div>").arg(textStyle, bodyInnerHtml);

	QString wrapperStyle = withDivider
		? QStringLiteral("margin-bottom:6px; padding-bottom:4px; border-bottom:1px solid #E2ECF8;")
		: QStringLiteral("margin-bottom:5px;");
	if (highlighted) {
		wrapperStyle += QStringLiteral(" background:#FFF6D6; border:1px solid #D8B860; padding:2px 4px;");
	}

	// Embed <a name='msg_<id>'></a> anchor so ChatPaneWidget can locate any message
	// for Go-to-Message navigation and exact Quote & Reply attribution.
	// Note: never place <br/> right before a <table> in Qt RichText, or QTextDocument inserts an empty line.
	return QStringLiteral(
		"<div style='%1'>"
		"<div style='margin:0;'><a name='msg_%2'><img src='%3' width='14' height='14' style='vertical-align:middle;'/></a> "
		"<span style='color:%4; font-weight:bold;'>%5 (%6)</span>%7</div>"
		"%8%9%10%11"
		"</div>")
		.arg(wrapperStyle)
		.arg(msg.id)
		.arg(iconUri, hdrColor, escapedSender, timeStr, tags, replyHtml, bodyHtml, attachHtml, reactHtml);
}

bool updateVoiceLabelInPlace(
		QTextDocument *doc,
		MessageKey msgId,
		const QString &title,
		const QString &meta,
		bool playing,
		const QString &progressText) {
	if (!doc || msgId == 0) return false;
	const QString targetHref = QStringLiteral("nostalgy://voice/%1").arg(msgId);
	for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
		bool found = false;
		for (auto it = block.begin(); !it.atEnd(); ++it) {
			const QTextFragment frag = it.fragment();
			if (frag.isValid() && frag.charFormat().anchorHref() == targetHref) {
				found = true;
				break;
			}
		}
		if (!found) continue;

		const QString kindTag = playing
			? QStringLiteral("|| [Пауза]")
			: QStringLiteral("▶ [Слушать]");
		const QString displayMeta = !progressText.isEmpty() ? progressText : meta;
		const QString metaStr = displayMeta.isEmpty()
			? QString()
			: QStringLiteral(" <span style='color:#555555;'>(%1)</span>").arg(displayMeta.toHtmlEscaped());
		const QString label = title.isEmpty() ? QStringLiteral("Голосовое сообщение") : title;
		const QString html = QStringLiteral(
			"<a href='%1' style='color:#005A20; text-decoration:none;'><b>%2</b> %3</a>%4")
			.arg(targetHref, kindTag, label.toHtmlEscaped(), metaStr);

		QTextCursor c(block);
		c.setPosition(block.position());
		c.setPosition(block.position() + qMax(0, block.length() - 1), QTextCursor::KeepAnchor);
		c.insertHtml(html);
		return true;
	}
	return false;
}

void handleAnchorClick(const QUrl &url, IShellBackend *backend, const ChatKey &chat) {
	if (!backend) return;
	if (url.scheme() == QStringLiteral("nostalgy")) {
		const QString host = url.host();
		const QString idStr = url.path().mid(1);
		bool ok = false;
		const MessageKey msgId = idStr.toLongLong(&ok);
		if (!ok || msgId == 0) return;
		if (host == QStringLiteral("media")) {
			backend->openMedia(chat, msgId);
		} else if (host == QStringLiteral("voice")) {
			backend->toggleVoicePlayback(chat, msgId);
		}
		return;
	}
	if (url.scheme() == QStringLiteral("http")
		|| url.scheme() == QStringLiteral("https")
		|| url.scheme() == QStringLiteral("tg")) {
		if (ProxyConfirmDialog::isProxyUrl(url.toString())) {
			backend->openProxyLink(url.toString());
			return;
		}
		QDesktopServices::openUrl(url);
	}
}

} // namespace Nostalgy::MessageRenderer
