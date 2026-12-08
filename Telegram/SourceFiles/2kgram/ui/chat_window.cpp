#include "2kgram/ui/chat_window.h"

#include "2kgram/model/shell_backend.h"
#include "2kgram/packs/smiley_manager.h"
#include "2kgram/ui/message_renderer.h"
#include "2kgram/ui/smiley_picker_popup.h"
#include "2kgram/ui/theme.h"
#include "2kgram/ui/widgets.h"

#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QEvent>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QMimeData>
#include <QtCore/QRegularExpression>
#include <QtCore/QStandardPaths>
#include <QtCore/QTextStream>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtGui/QAbstractTextDocumentLayout>
#include <QtGui/QClipboard>
#include <QtGui/QDesktopServices>
#include <QtGui/QDragEnterEvent>
#include <QtGui/QDragLeaveEvent>
#include <QtGui/QDragMoveEvent>
#include <QtGui/QDropEvent>
#include <QtGui/QFontMetrics>
#include <QtGui/QImageReader>
#include <QtGui/QKeyEvent>
#include <QtGui/QKeySequence>
#include <QtGui/QLinearGradient>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtGui/QShortcut>
#include <QtGui/QTextBlock>
#include <QtGui/QTextCursor>
#include <QtGui/QTextDocument>
#include <QtGui/QWheelEvent>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFrame>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMenu>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QToolTip>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QWidgetAction>

namespace Gram2k {

// --- Gradient Text Views ---

QipGradientTextBrowser::QipGradientTextBrowser(QWidget *parent)
: QTextBrowser(parent) {
	setOpenExternalLinks(false);
	setFrameShape(QFrame::StyledPanel);
	setStyleSheet(QStringLiteral(
		"QTextBrowser { border: 1px solid #A0A0A0; background: transparent; color: #000000; font-family: 'Tahoma'; font-size: 8pt; }"
	));
	viewport()->setAutoFillBackground(false);
	viewport()->setMouseTracking(true);
}

void QipGradientTextBrowser::paintEvent(QPaintEvent *event) {
	QPainter p(viewport());
	QLinearGradient grad(0, 0, viewport()->width(), 0);
	grad.setColorAt(0.0, Theme::Colors::ChatGradLeft);
	grad.setColorAt(1.0, Theme::Colors::ChatGradRight);
	p.fillRect(viewport()->rect(), grad);
	p.end();
	QTextBrowser::paintEvent(event);
}

void QipGradientTextBrowser::mousePressEvent(QMouseEvent *event) {
	if (event->button() == Qt::LeftButton) {
		const QString href = anchorAt(event->pos());
		if (href.startsWith(QStringLiteral("gram2k://"))) {
			_pressedActionHref = href;
			event->accept();
			return;
		}
	}
	_pressedActionHref.clear();
	QTextBrowser::mousePressEvent(event);
}

void QipGradientTextBrowser::mouseMoveEvent(QMouseEvent *event) {
	const QString href = anchorAt(event->pos());
	if (!href.isEmpty()) {
		viewport()->setCursor(Qt::PointingHandCursor);
		if (href.startsWith(QStringLiteral("gram2k://copy/"))) {
			setToolTip(QStringLiteral("Нажмите, чтобы скопировать"));
		} else if (href.startsWith(QStringLiteral("gram2k://media/"))) {
			setToolTip(QStringLiteral("Нажмите, чтобы открыть"));
		} else if (href.startsWith(QStringLiteral("gram2k://voice/"))) {
			setToolTip(QStringLiteral("Воспроизвести / пауза"));
		} else {
			setToolTip(href);
		}
	} else {
		viewport()->setCursor(Qt::IBeamCursor);
		if (!toolTip().isEmpty()) {
			setToolTip(QString());
		}
	}
	QTextBrowser::mouseMoveEvent(event);
}

void QipGradientTextBrowser::mouseReleaseEvent(QMouseEvent *event) {
	if (event->button() == Qt::LeftButton && !_pressedActionHref.isEmpty()) {
		const QString href = _pressedActionHref;
		_pressedActionHref.clear();
		if (anchorAt(event->pos()) == href) {
			Q_EMIT anchorClicked(QUrl(href));
		}
		event->accept();
		return;
	}
	QTextBrowser::mouseReleaseEvent(event);
}

namespace {

constexpr int kMaxStagedAttachments = 20;

bool isImageExt(const QString &ext) {
	const QString e = ext.toLower();
	return e == QLatin1String("png")
		|| e == QLatin1String("jpg")
		|| e == QLatin1String("jpeg")
		|| e == QLatin1String("webp")
		|| e == QLatin1String("bmp")
		|| e == QLatin1String("gif");
}

bool isCompressibleMediaExt(const QString &ext) {
	const QString e = ext.toLower();
	return e == QLatin1String("png")
		|| e == QLatin1String("jpg")
		|| e == QLatin1String("jpeg")
		|| e == QLatin1String("webp")
		|| e == QLatin1String("bmp")
		|| e == QLatin1String("mp4")
		|| e == QLatin1String("mov")
		|| e == QLatin1String("mkv")
		|| e == QLatin1String("webm")
		|| e == QLatin1String("avi");
}

QString formatAttachmentBytes(qint64 bytes) {
	if (bytes <= 0) return QString();
	if (bytes < 1024) return QStringLiteral("%1 Б").arg(bytes);
	if (bytes < 1024 * 1024) return QStringLiteral("%1 КБ").arg(QString::number(bytes / 1024.0, 'f', 1));
	return QStringLiteral("%1 МБ").arg(QString::number(bytes / (1024.0 * 1024.0), 'f', 1));
}

QStringList extractLocalFilePaths(const QMimeData *mime) {
	QStringList out;
	if (!mime || !mime->hasUrls()) return out;
	for (const QUrl &url : mime->urls()) {
		if (!url.isLocalFile()) continue;
		const QString local = url.toLocalFile();
		const QFileInfo fi(local);
		if (fi.exists() && fi.isFile()) {
			out.append(local);
		}
	}
	return out;
}

bool hasAttachableMimeData(const QMimeData *mime) {
	if (!mime) return false;
	if (!extractLocalFilePaths(mime).isEmpty()) return true;
	if (mime->hasImage()) {
		const QImage img = qvariant_cast<QImage>(mime->imageData());
		if (!img.isNull()) return true;
	}
	return false;
}

PendingAttachment buildAttachmentFromFile(const QString &path) {
	PendingAttachment att;
	const QFileInfo fi(path);
	att.filePath = path;
	att.displayName = fi.fileName().isEmpty() ? path : fi.fileName();
	att.fileSize = fi.size();
	att.isImage = isImageExt(fi.suffix());
	if (att.isImage) {
		QImageReader reader(path);
		reader.setAutoTransform(true);
		const QSize orig = reader.size();
		if (orig.isValid() && (orig.width() > 64 || orig.height() > 64)) {
			reader.setScaledSize(orig.scaled(64, 64, Qt::KeepAspectRatio));
		}
		QImage thumb = reader.read();
		if (!thumb.isNull()) {
			att.thumbnail = thumb.scaled(30, 30, Qt::KeepAspectRatio, Qt::SmoothTransformation);
		}
	}
	return att;
}

std::optional<PendingAttachment> buildAttachmentFromClipboardImage(const QMimeData *mime) {
	if (!mime || !mime->hasImage()) return std::nullopt;
	const QImage img = qvariant_cast<QImage>(mime->imageData());
	if (img.isNull()) return std::nullopt;

	PendingAttachment att;
	att.pastedImage = img;
	att.isImage = true;
	QString ext = QStringLiteral("png");
	if (mime->hasFormat(QStringLiteral("image/png"))) {
		att.pastedBytes = mime->data(QStringLiteral("image/png"));
		ext = QStringLiteral("png");
	} else if (mime->hasFormat(QStringLiteral("image/jpeg"))) {
		att.pastedBytes = mime->data(QStringLiteral("image/jpeg"));
		ext = QStringLiteral("jpg");
	} else if (mime->hasFormat(QStringLiteral("image/gif"))) {
		att.pastedBytes = mime->data(QStringLiteral("image/gif"));
		ext = QStringLiteral("gif");
	} else if (mime->hasFormat(QStringLiteral("image/webp"))) {
		att.pastedBytes = mime->data(QStringLiteral("image/webp"));
		ext = QStringLiteral("webp");
	}
	att.displayName = QStringLiteral("image_%1.%2")
		.arg(QDateTime::currentDateTime().toString(QStringLiteral("HHmmss")), ext);
	att.fileSize = att.pastedBytes.size();
	att.thumbnail = img.scaled(30, 30, Qt::KeepAspectRatio, Qt::SmoothTransformation);
	return att;
}

} // namespace

QipGradientPlainTextEdit::QipGradientPlainTextEdit(QWidget *parent)
: QPlainTextEdit(parent) {
	setFrameShape(QFrame::StyledPanel);
	setStyleSheet(QStringLiteral(
		"QPlainTextEdit { border: 1px solid #A0A0A0; background: transparent; color: #000000; font-family: 'Tahoma'; font-size: 8pt; }"
	));
	viewport()->setAutoFillBackground(false);
	viewport()->setMouseTracking(true);
}

void QipGradientPlainTextEdit::setMimePasteHandler(std::function<bool(const QMimeData *)> handler) {
	_mimePasteHandler = std::move(handler);
}

void QipGradientPlainTextEdit::paintEvent(QPaintEvent *event) {
	QPainter p(viewport());
	QLinearGradient grad(0, 0, viewport()->width(), 0);
	grad.setColorAt(0.0, Theme::Colors::ChatGradLeft);
	grad.setColorAt(1.0, Theme::Colors::ChatGradRight);
	p.fillRect(viewport()->rect(), grad);
	p.end();
	QPlainTextEdit::paintEvent(event);
}

bool QipGradientPlainTextEdit::canInsertFromMimeData(const QMimeData *source) const {
	if (hasAttachableMimeData(source)) {
		return true;
	}
	return QPlainTextEdit::canInsertFromMimeData(source);
}

void QipGradientPlainTextEdit::insertFromMimeData(const QMimeData *source) {
	if (_mimePasteHandler && source && _mimePasteHandler(source)) {
		return;
	}
	QPlainTextEdit::insertFromMimeData(source);
}

// --- QipChatTabBar ---

QipChatTabBar::QipChatTabBar(QWidget *parent)
: QWidget(parent) {
	setFixedHeight(24);
	setMouseTracking(true);
	setFont(Theme::uiFont(8, false));
}

void QipChatTabBar::setTabs(const QVector<TabEntry> &tabs, const ChatKey &activeChat) {
	_tabs = tabs;
	_activeChat = activeChat;
	update();
}

QVector<QipChatTabBar::TabLayout> QipChatTabBar::computeLayouts() const {
	QVector<TabLayout> layouts;
	layouts.reserve(_tabs.size());
	const QFontMetrics fm(font());
	int x = 3;
	for (const auto &t : _tabs) {
		const bool active = (t.chat == _activeChat);
		const int textW = qMin(132, fm.horizontalAdvance(t.title));
		const int w = qMax(72, 22 + textW + (active ? 22 : 10));
		const QRect r(x, active ? 1 : 3, w, active ? height() - 1 : height() - 3);
		const QRect closeR = active ? QRect(r.right() - 16, r.top() + 4, 13, 13) : QRect();
		layouts.append({ r, closeR });
		x += w + 1;
	}
	return layouts;
}

void QipChatTabBar::paintEvent(QPaintEvent *) {
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing, false);
	p.fillRect(rect(), Theme::Colors::WindowFace);
	p.setPen(QColor(0xA0, 0xA0, 0xA0));
	p.drawLine(0, height() - 1, width(), height() - 1);

	const auto layouts = computeLayouts();
	const QPixmap closePm = Theme::iconPixmap(Theme::IconId::TabClose, 12);

	for (int i = 0; i < _tabs.size(); ++i) {
		const auto &t = _tabs[i];
		const auto &lay = layouts[i];
		const bool active = (t.chat == _activeChat);
		const bool hover = (i == _hoverTab);

		QLinearGradient grad(0, lay.rect.top(), 0, lay.rect.bottom());
		if (active) {
			grad.setColorAt(0.0, QColor(0xFC, 0xFC, 0xFC));
			grad.setColorAt(1.0, Theme::Colors::WindowFace);
		} else if (hover) {
			grad.setColorAt(0.0, QColor(0xF6, 0xFA, 0xFF));
			grad.setColorAt(1.0, QColor(0xDC, 0xEA, 0xF8));
		} else {
			grad.setColorAt(0.0, QColor(0xEC, 0xEC, 0xEC));
			grad.setColorAt(1.0, QColor(0xDC, 0xDC, 0xDC));
		}

		p.fillRect(lay.rect, grad);
		p.setPen(active ? QColor(0x88, 0x88, 0x88) : QColor(0xB0, 0xB0, 0xB0));
		p.drawLine(lay.rect.left(), lay.rect.bottom(), lay.rect.left(), lay.rect.top() + 2);
		p.drawPoint(lay.rect.left() + 1, lay.rect.top() + 1);
		p.drawLine(lay.rect.left() + 2, lay.rect.top(), lay.rect.right() - 2, lay.rect.top());
		p.drawPoint(lay.rect.right() - 1, lay.rect.top() + 1);
		p.drawLine(lay.rect.right(), lay.rect.top() + 2, lay.rect.right(), lay.rect.bottom());

		if (active) {
			p.setPen(Theme::Colors::WindowFace);
			p.drawLine(lay.rect.left() + 1, height() - 1, lay.rect.right() - 1, height() - 1);
		}

		const QPixmap ico = Theme::iconPixmap(
			t.hasUnread ? Theme::IconId::IncomingMessage : Theme::statusIconId(t.status), 14);
		p.drawPixmap(lay.rect.left() + 4, lay.rect.top() + (lay.rect.height() - ico.height()) / 2, ico);

		p.setFont(Theme::uiFont(8, active || t.hasUnread));
		p.setPen(QColor(0x00, 0x00, 0x00));
		const int rightMargin = active ? 20 : 6;
		const QRect textR(lay.rect.left() + 21, lay.rect.top(), lay.rect.width() - 21 - rightMargin, lay.rect.height());
		p.drawText(textR, Qt::AlignVCenter | Qt::AlignLeft, p.fontMetrics().elidedText(t.title, Qt::ElideRight, textR.width()));

		if (active && !closePm.isNull()) {
			p.drawPixmap(lay.closeRect.topLeft(), closePm);
		}
	}
}

void QipChatTabBar::mousePressEvent(QMouseEvent *event) {
	const auto layouts = computeLayouts();
	for (int i = 0; i < _tabs.size(); ++i) {
		if (!layouts[i].rect.contains(event->pos())) continue;
		if (event->button() == Qt::MiddleButton) {
			Q_EMIT tabCloseRequested(_tabs[i].chat);
			return;
		}
		if (event->button() == Qt::LeftButton) {
			if (!layouts[i].closeRect.isNull() && layouts[i].closeRect.contains(event->pos())) {
				Q_EMIT tabCloseRequested(_tabs[i].chat);
			} else {
				Q_EMIT tabSelected(_tabs[i].chat);
			}
			return;
		}
	}
}

void QipChatTabBar::mouseMoveEvent(QMouseEvent *event) {
	const auto layouts = computeLayouts();
	int nextHover = -1;
	for (int i = 0; i < _tabs.size(); ++i) {
		if (layouts[i].rect.contains(event->pos())) {
			nextHover = i;
			break;
		}
	}
	if (nextHover != _hoverTab) {
		_hoverTab = nextHover;
		update();
	}
}

void QipChatTabBar::leaveEvent(QEvent *) {
	if (_hoverTab != -1) {
		_hoverTab = -1;
		update();
	}
}

// --- ChatPaneWidget ---

ChatPaneWidget::ChatPaneWidget(const ChatKey &chat, IShellBackend *backend, QWidget *parent)
: QWidget(parent)
, _chat(chat)
, _backend(backend) {
	setupUi();
	updateHeader();
	refreshTopicSelector();
	reloadMessages();

	if (_backend) {
		connect(_backend, &IShellBackend::contactUpdated, this, [this](PeerKey id) {
			if (id == _chat.peerId) updateHeader();
		});
		connect(_backend, &IShellBackend::topicsChanged, this, [this](PeerKey id) {
			if (id == _chat.peerId) {
				refreshTopicSelector();
				updateHeader();
			}
		});
		connect(_backend, &IShellBackend::messageAdded, this, [this](const ChatKey &key, const MessageItem &msg) {
			if (key == _chat) {
				if (!_renderedMessages.contains(msg.id)) {
					_renderedMessages.insert(msg.id, msg);
					_renderedOrder.append(msg.id);
					if (_lastOldestMsgId == 0 && msg.id > 0) {
						_lastOldestMsgId = msg.id;
					}
					appendMessageHtml(msg);
				}
			}
		});
		connect(_backend, &IShellBackend::messageUpdated, this, [this](const ChatKey &key, const MessageItem &) {
			if (key == _chat) reloadMessages();
		});
		connect(_backend, &IShellBackend::messageThumbnailReady, this,
			[this](PeerKey peerId, MessageKey msgId, const QImage &thumb) {
				if (peerId != _chat.peerId || !_historyView || thumb.isNull()) return;
				const auto it = _renderedMessages.find(msgId);
				if (it == _renderedMessages.end()) return;
				it->thumbnail = thumb;
				if (auto *doc = _historyView->document()) {
					const QString thumbUri = QStringLiteral("gram2k-thumb://%1").arg(msgId);
					doc->addResource(QTextDocument::ImageResource, QUrl(thumbUri), thumb);
				}
				_historyView->viewport()->update();
			});
		connect(_backend, &IShellBackend::voicePlaybackStateChanged, this,
			[this](PeerKey peerId, MessageKey msgId, bool playing, const QString &progressText) {
				if (peerId != _chat.peerId || !_historyView) return;
				const auto it = _renderedMessages.find(msgId);
				if (it == _renderedMessages.end()) return;
				it->isVoicePlaying = playing;
				it->voiceProgressText = progressText;
				auto *sb = _historyView->verticalScrollBar();
				const int savedScroll = sb ? sb->value() : 0;
				_reloadingHistory = true;
				MessageRenderer::updateVoiceLabelInPlace(
					_historyView->document(),
					msgId,
					it->attachmentTitle,
					it->attachmentMeta,
					playing,
					progressText);
				if (sb) {
					sb->setValue(qMin(savedScroll, sb->maximum()));
				}
				_reloadingHistory = false;
			});
	}
}

ChatPaneWidget::~ChatPaneWidget() {
	updateAnimatorAttachment(false);
}

void ChatPaneWidget::setupUi() {
	setFont(Theme::uiFont(8, false));

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(4, 3, 4, 4);
	root->setSpacing(3);

	// 1. Top contact header (hidden in Compact Mode)
	_topHeader = new QWidget(this);
	auto *hdrLay = new QHBoxLayout(_topHeader);
	hdrLay->setContentsMargins(0, 0, 0, 2);
	hdrLay->setSpacing(4);

	_avatarLabel = new QLabel(_topHeader);
	_avatarLabel->setFixedSize(40, 40);
	_avatarLabel->setAlignment(Qt::AlignCenter);
	_avatarLabel->setCursor(Qt::PointingHandCursor);
	_avatarLabel->setToolTip(QStringLiteral("Открыть информацию о профиле"));
	_avatarLabel->setContentsMargins(0, 0, 0, 0);
	_avatarLabel->setStyleSheet(QStringLiteral(
		"QLabel { background: #F8F8F8; border: 1px solid #9A9A9A; padding: 0px; }"
	));
	_avatarLabel->setPixmap(Theme::iconPixmap(Theme::IconId::AppLogoLarge, 36));
	_avatarLabel->installEventFilter(this);
	hdrLay->addWidget(_avatarLabel);

	auto *infoCol = new QVBoxLayout();
	infoCol->setContentsMargins(0, 0, 0, 0);
	infoCol->setSpacing(2);

	auto *fieldsRow = new QHBoxLayout();
	fieldsRow->setSpacing(4);

	const QString fieldStyle = QStringLiteral(
		"QLabel { background: #EDEDED; color: #000000; border: 1px solid #B8B8B8; border-bottom-color: #FFFFFF; border-right-color: #FFFFFF; padding: 1px 6px; font-family: 'Tahoma'; font-size: 8pt; }"
	);

	_nameField = new QLabel(_topHeader);
	_nameField->setFixedHeight(20);
	_nameField->setAlignment(Qt::AlignCenter);
	_nameField->setStyleSheet(fieldStyle);
	fieldsRow->addWidget(_nameField, 2);

	_handleField = new QLabel(_topHeader);
	_handleField->setFixedHeight(20);
	_handleField->setAlignment(Qt::AlignCenter);
	_handleField->setStyleSheet(fieldStyle);
	fieldsRow->addWidget(_handleField, 1);

	infoCol->addLayout(fieldsRow);

	auto *subRow = new QHBoxLayout();
	subRow->setContentsMargins(0, 0, 0, 0);
	subRow->setSpacing(4);

	_statusLine = new QLabel(_topHeader);
	_statusLine->setFixedHeight(18);
	_statusLine->setStyleSheet(QStringLiteral("QLabel { color: #666666; font-family: 'Tahoma'; font-size: 8pt; padding-left: 2px; }"));
	subRow->addWidget(_statusLine, 1);

	_topicCombo = new QComboBox(_topHeader);
	_topicCombo->setFixedHeight(19);
	_topicCombo->setMinimumWidth(140);
	_topicCombo->setMaximumWidth(210);
	_topicCombo->setStyleSheet(QStringLiteral(
		"QComboBox { background: #FFFFFF; color: #004080; border: 1px solid #A0A0A0; padding: 0 4px; font-family: 'Tahoma'; font-size: 8pt; }"
	));
	_topicCombo->setVisible(false);
	connect(_topicCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int idx) {
		if (_updatingTopicCombo || idx < 0) return;
		const MessageKey topicId = _topicCombo->itemData(idx).toLongLong();
		if (topicId != _chat.topicRootId) {
			Q_EMIT switchTopicRequested(ChatKey{ _chat.peerId, topicId });
		}
	});
	subRow->addWidget(_topicCombo);

	infoCol->addLayout(subRow);
	hdrLay->addLayout(infoCol, 1);

	auto *rightBtns = new QVBoxLayout();
	rightBtns->setContentsMargins(0, 0, 0, 0);
	rightBtns->setSpacing(2);
	auto *rightTop = new QHBoxLayout();
	rightTop->setSpacing(2);

	_btnUserInfo = new QipToolButton(_topHeader);
	_btnUserInfo->setIcon(Theme::icon(Theme::IconId::UserInfo));
	_btnUserInfo->setToolTip(QStringLiteral("Информация о контакте / группе / канале"));
	connect(_btnUserInfo, &QToolButton::clicked, this, [this] { Q_EMIT userDetailsRequested(_chat.peerId); });
	rightTop->addWidget(_btnUserInfo);

	_btnModeToggle = new QipToolButton(_topHeader);
	_btnModeToggle->setIcon(Theme::icon(Theme::IconId::ModeToggle));
	_btnModeToggle->setToolTip(QStringLiteral("Переключить режим: Окно с вкладками / Отдельные окна"));
	connect(_btnModeToggle, &QToolButton::clicked, this, &ChatPaneWidget::toggleWindowModeRequested);
	rightTop->addWidget(_btnModeToggle);

	rightBtns->addLayout(rightTop);
	rightBtns->addStretch(1);
	hdrLay->addLayout(rightBtns);

	root->addWidget(_topHeader);

	// 2. Splitter: Message history + middle toolbar + input
	auto *splitter = new QSplitter(Qt::Vertical, this);
	splitter->setHandleWidth(4);
	splitter->setChildrenCollapsible(false);
	splitter->setStyleSheet(QStringLiteral("QSplitter::handle { background: #F0F0F0; }"));

	_historyView = new QipGradientTextBrowser(splitter);
	_historyView->setOpenLinks(false);
	_historyView->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(_historyView, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
		MessageRenderer::handleAnchorClick(
			url,
			_backend,
			_chat,
			&_renderedMessages,
			[this](const QString &) { showCopyToast(); });
	});
	connect(_historyView, &QWidget::customContextMenuRequested, this, &ChatPaneWidget::showHistoryContextMenu);
	setAcceptDrops(true);
	_historyView->setAcceptDrops(true);
	_historyView->viewport()->setAcceptDrops(true);
	_historyView->installEventFilter(this);
	_historyView->viewport()->installEventFilter(this);
	if (auto *sb = _historyView->verticalScrollBar()) {
		sb->installEventFilter(this);
	}

	_loadingOlderLabel = new QLabel(QStringLiteral("Загрузка более ранних сообщений..."), _historyView->viewport());
	_loadingOlderLabel->setStyleSheet(QStringLiteral(
		"QLabel { background: #E4F0FC; border: 1px solid #9CB8D8; color: #204A7A; "
		"font-family: Tahoma; font-size: 7.5pt; padding: 2px 8px; }"));
	_loadingOlderLabel->adjustSize();
	_loadingOlderLabel->hide();

	_copyToastLabel = new QLabel(_historyView->viewport());
	_copyToastLabel->setStyleSheet(QStringLiteral(
		"QLabel { background: #E4F0FC; border: 1px solid #357EC9; color: #0B3566; "
		"font-family: Tahoma; font-size: 8pt; font-weight: bold; padding: 3px 9px; }"));
	_copyToastLabel->hide();
	_copyToastTimer = new QTimer(this);
	_copyToastTimer->setSingleShot(true);
	connect(_copyToastTimer, &QTimer::timeout, _copyToastLabel, &QWidget::hide);

	_scrollDownBtn = new QipScrollDownButton(_historyView->viewport());
	_scrollDownBtn->hide();
	connect(_scrollDownBtn, &QToolButton::clicked, this, &ChatPaneWidget::scrollToBottom);

	if (auto *sb = _historyView->verticalScrollBar()) {
		connect(sb, &QScrollBar::valueChanged, this, [this](int value) {
			updateScrollDownButtonVisibility();
			if (_reloadingHistory) return;
			auto *bar = _historyView->verticalScrollBar();
			if (!bar) return;
			const int maxVal = bar->maximum();
			const bool atBottom = (maxVal <= 0) || ((maxVal - value) <= 24);
			if (!_initialPinToBottom) {
				_userScrolledDuringRestore = true;
				if (!atBottom) {
					_hasUserScrolled = true;
				} else {
					_hasUserScrolled = false;
					if (window() && window()->isActiveWindow() && _backend) {
						_backend->markChatRead(_chat);
					}
				}
			}
			if (!_backend) return;
			if (maxVal > 0 && value <= 36
				&& _hasUserScrolled
				&& !_initialPinToBottom
				&& _backend->hasMoreOlderMessages(_chat)
				&& !_backend->isLoadingOlderMessages(_chat)) {
				setLoadingOlderIndicatorVisible(true);
				_backend->loadOlderMessages(_chat);
			}
		});
		connect(sb, &QScrollBar::rangeChanged, this, [this](int, int newMax) {
			if (!_reloadingHistory && (_initialPinToBottom || !_hasUserScrolled) && _pendingJumpMsgId == 0 && newMax > 0) {
				if (auto *bar = _historyView ? _historyView->verticalScrollBar() : nullptr) {
					_reloadingHistory = true;
					bar->setValue(newMax);
					_reloadingHistory = false;
				}
			}
			updateScrollDownButtonVisibility();
		});
	}

	splitter->addWidget(_historyView);

	// Lower container holds middle toolbar + input box (or read-only channel bar)
	auto *lowerBox = new QWidget(splitter);
	auto *lowerLay = new QVBoxLayout(lowerBox);
	lowerLay->setContentsMargins(0, 0, 0, 0);
	lowerLay->setSpacing(3);

	// 3. Middle toolbar (always visible in both Normal & Compact modes!)
	auto *midBar = new QHBoxLayout();
	midBar->setContentsMargins(0, 1, 0, 1);
	midBar->setSpacing(2);

	_charCountLabel = new QLabel(QStringLiteral("0"), lowerBox);
	_charCountLabel->setFixedSize(34, 19);
	_charCountLabel->setAlignment(Qt::AlignCenter);
	_charCountLabel->setStyleSheet(QStringLiteral(
		"QLabel { background: #EDEDED; color: #000000; border: 1px solid #B0B0B0; font-family: 'Tahoma'; font-size: 8pt; }"
	));
	midBar->addWidget(_charCountLabel);

	_btnSmiley = new QipToolButton(lowerBox);
	_btnSmiley->setIcon(Theme::icon(Theme::IconId::Smiley));
	_btnSmiley->setToolTip(QStringLiteral("Смайлы"));
	connect(_btnSmiley, &QToolButton::clicked, this, &ChatPaneWidget::showSmileyPopup);
	midBar->addWidget(_btnSmiley);

	_btnQuote = new QipToolButton(lowerBox);
	_btnQuote->setIcon(Theme::icon(Theme::IconId::Quote));
	_btnQuote->setToolTip(QStringLiteral("Цитировать выделенный текст и ответить (Quote & Reply)"));
	connect(_btnQuote, &QToolButton::clicked, this, [this] {
		quoteSelectionOrCursor(true);
	});
	midBar->addWidget(_btnQuote);

	auto *btnClear = new QipToolButton(lowerBox);
	btnClear->setIcon(Theme::icon(Theme::IconId::ClearChat));
	btnClear->setToolTip(QStringLiteral("Очистить поле ввода"));
	connect(btnClear, &QToolButton::clicked, this, [this] { _inputEdit->clear(); });
	midBar->addWidget(btnClear);

	auto *btnHist = new QipToolButton(lowerBox);
	btnHist->setIcon(Theme::icon(Theme::IconId::History));
	btnHist->setToolTip(QStringLiteral("История сообщений"));
	connect(btnHist, &QToolButton::clicked, this, [this] { Q_EMIT historyRequested(_chat.peerId); });
	midBar->addWidget(btnHist);

	auto *btnSave = new QipToolButton(lowerBox);
	btnSave->setIcon(Theme::icon(Theme::IconId::SaveChat));
	btnSave->setToolTip(QStringLiteral("Сохранить переписку"));
	connect(btnSave, &QToolButton::clicked, this, &ChatPaneWidget::saveHistoryToFile);
	midBar->addWidget(btnSave);

	_typingBar = new QLabel(QStringLiteral("..."), lowerBox);
	_typingBar->setFixedHeight(19);
	_typingBar->setAlignment(Qt::AlignCenter);
	_typingBar->setStyleSheet(QStringLiteral(
		"QLabel { background: #EAEAEA; color: #333333; border: 1px solid #C0C0C0; font-family: 'Tahoma'; font-size: 8pt; }"
	));
	midBar->addWidget(_typingBar, 1);

	_btnCompactToggle = new QipToolButton(lowerBox);
	_btnCompactToggle->setCheckable(true);
	_btnCompactToggle->setIcon(Theme::icon(Theme::IconId::CompactToggle));
	_btnCompactToggle->setToolTip(QStringLiteral("Вкл/выкл компактный режим окна"));
	connect(_btnCompactToggle, &QToolButton::clicked, this, &ChatPaneWidget::toggleCompactModeRequested);
	midBar->addWidget(_btnCompactToggle);

	auto *btnMidClose = new QipToolButton(lowerBox);
	btnMidClose->setIcon(Theme::icon(Theme::IconId::CloseBtn));
	btnMidClose->setToolTip(QStringLiteral("Закрыть диалог"));
	connect(btnMidClose, &QToolButton::clicked, this, [this] { Q_EMIT closeRequested(_chat); });
	midBar->addWidget(btnMidClose);

	lowerLay->addLayout(midBar);

	// 4. Input box (for writable chats) + Read-only banner (for broadcast channels)
	_inputContainer = new QWidget(lowerBox);
	auto *inpLay = new QVBoxLayout(_inputContainer);
	inpLay->setContentsMargins(0, 0, 0, 0);
	inpLay->setSpacing(2);

	_replyBanner = new QWidget(_inputContainer);
	_replyBanner->setObjectName(QStringLiteral("QipReplyBanner"));
	_replyBanner->setStyleSheet(QStringLiteral(
		"QWidget#QipReplyBanner { background: #EBF4FD; border: 1px solid #96B8DC; border-left: 3px solid #357EC9; }"
	));
	auto *repLay = new QHBoxLayout(_replyBanner);
	repLay->setContentsMargins(6, 2, 4, 2);
	repLay->setSpacing(4);
	_replyBannerLabel = new QLabel(_replyBanner);
	_replyBannerLabel->setStyleSheet(QStringLiteral("QLabel { color: #163C66; font-family: 'Tahoma'; font-size: 8pt; background: transparent; border: none; }"));
	_replyBannerLabel->setTextFormat(Qt::RichText);
	_replyBannerLabel->setWordWrap(false);
	repLay->addWidget(_replyBannerLabel, 1);
	auto *btnCancelReply = new QipToolButton(_replyBanner);
	btnCancelReply->setFixedSize(18, 18);
	btnCancelReply->setIcon(Theme::icon(Theme::IconId::CloseBtn));
	btnCancelReply->setToolTip(QStringLiteral("Отменить ответ / цитату (Esc)"));
	connect(btnCancelReply, &QToolButton::clicked, this, &ChatPaneWidget::clearPendingReply);
	repLay->addWidget(btnCancelReply);
	_replyBanner->setVisible(false);
	inpLay->addWidget(_replyBanner);

	// Staged attachments strip (shown when 1+ files/images are attached via button, Drag&Drop, or Ctrl+V)
	_attachStrip = new QWidget(_inputContainer);
	_attachStrip->setObjectName(QStringLiteral("QipAttachStrip"));
	_attachStrip->setStyleSheet(QStringLiteral(
		"QWidget#QipAttachStrip { background: #EBF4FD; border: 1px solid #96B8DC; border-left: 3px solid #357EC9; }"
	));
	auto *attOuter = new QVBoxLayout(_attachStrip);
	attOuter->setContentsMargins(5, 2, 4, 3);
	attOuter->setSpacing(2);

	auto *attHdr = new QHBoxLayout();
	attHdr->setContentsMargins(0, 0, 0, 0);
	attHdr->setSpacing(6);
	_attachSummaryLabel = new QLabel(_attachStrip);
	_attachSummaryLabel->setStyleSheet(QStringLiteral(
		"QLabel { color: #163C66; font-family: 'Tahoma'; font-size: 7.5pt; font-weight: bold; background: transparent; border: none; }"
	));
	attHdr->addWidget(_attachSummaryLabel);

	_cbCompressMedia = new QCheckBox(QStringLiteral("Сжать фото / видео"), _attachStrip);
	_cbCompressMedia->setStyleSheet(QStringLiteral(
		"QCheckBox { color: #163C66; font-family: 'Tahoma'; font-size: 7.5pt; background: transparent; spacing: 4px; }"
	));
	_cbCompressMedia->setChecked(true);
	connect(_cbCompressMedia, &QCheckBox::toggled, this, [this](bool checked) {
		_compressPendingMedia = checked;
	});
	attHdr->addWidget(_cbCompressMedia);
	attHdr->addStretch(1);

	auto *btnAddMore = new QToolButton(_attachStrip);
	btnAddMore->setFixedSize(18, 18);
	btnAddMore->setText(QStringLiteral("+"));
	btnAddMore->setToolTip(QStringLiteral("Добавить ещё файлы..."));
	btnAddMore->setStyleSheet(QStringLiteral(
		"QToolButton { background: #FFFFFF; color: #163C66; border: 1px solid #96B8DC; "
		"font-family: 'Tahoma'; font-size: 9pt; font-weight: bold; padding: 0; }"
		"QToolButton:hover { background: #D8ECFF; border-color: #357EC9; }"
	));
	connect(btnAddMore, &QToolButton::clicked, this, [this] {
		const QStringList files = QFileDialog::getOpenFileNames(
			this,
			QStringLiteral("Добавить файлы к сообщению"),
			QString(),
			QStringLiteral("Все файлы (*.*)"));
		if (!files.isEmpty()) {
			stageFiles(files, std::nullopt);
		}
	});
	attHdr->addWidget(btnAddMore);

	auto *btnClearAttach = new QipToolButton(_attachStrip);
	btnClearAttach->setFixedSize(18, 18);
	btnClearAttach->setIcon(Theme::icon(Theme::IconId::CloseBtn));
	btnClearAttach->setToolTip(QStringLiteral("Убрать все вложения (Esc)"));
	connect(btnClearAttach, &QToolButton::clicked, this, &ChatPaneWidget::clearPendingAttachments);
	attHdr->addWidget(btnClearAttach);
	attOuter->addLayout(attHdr);

	_attachScroll = new QScrollArea(_attachStrip);
	_attachScroll->setFrameShape(QFrame::NoFrame);
	_attachScroll->setWidgetResizable(true);
	_attachScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	_attachScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	_attachScroll->setFixedHeight(42);
	_attachScroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));
	_attachScroll->viewport()->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
	_attachChipsHost = new QWidget(_attachScroll);
	_attachChipsHost->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
	_attachChipsLayout = new QHBoxLayout(_attachChipsHost);
	_attachChipsLayout->setContentsMargins(0, 0, 0, 0);
	_attachChipsLayout->setSpacing(4);
	_attachChipsLayout->addStretch(1);
	_attachScroll->setWidget(_attachChipsHost);
	attOuter->addWidget(_attachScroll);

	_attachStrip->setVisible(false);
	inpLay->addWidget(_attachStrip);

	_inputEdit = new QipGradientPlainTextEdit(_inputContainer);
	_inputEdit->setMinimumHeight(44);
	_inputEdit->setAcceptDrops(true);
	_inputEdit->viewport()->setAcceptDrops(true);
	_inputEdit->installEventFilter(this);
	_inputEdit->viewport()->installEventFilter(this);
	_inputEdit->setMimePasteHandler([this](const QMimeData *mime) {
		return handleMimePaste(mime);
	});
	connect(_inputEdit, &QPlainTextEdit::textChanged, this, [this] {
		_charCountLabel->setText(QString::number(_inputEdit->toPlainText().size()));
	});
	inpLay->addWidget(_inputEdit, 1);
	lowerLay->addWidget(_inputContainer, 1);

	_dropOverlayLabel = new QLabel(QStringLiteral("Отпустите файл(ы), чтобы прикрепить к сообщению"), _inputEdit);
	_dropOverlayLabel->setAlignment(Qt::AlignCenter);
	_dropOverlayLabel->setWordWrap(true);
	_dropOverlayLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
	_dropOverlayLabel->setStyleSheet(QStringLiteral(
		"QLabel { background: rgba(228, 240, 252, 236); border: 2px dashed #357EC9; "
		"color: #0B3566; font-family: 'Tahoma'; font-size: 8.5pt; font-weight: bold; padding: 2px 6px; }"
	));
	_dropOverlayLabel->hide();

	_readOnlyBanner = new QWidget(lowerBox);
	auto *roLay = new QHBoxLayout(_readOnlyBanner);
	roLay->setContentsMargins(6, 6, 6, 6);
	roLay->setSpacing(8);
	auto *roLbl = new QLabel(QStringLiteral("Канал только для чтения — отправка сообщений отключена."), _readOnlyBanner);
	roLbl->setStyleSheet(QStringLiteral("QLabel { color: #506478; font-style: italic; }"));
	roLay->addWidget(roLbl, 1);
	_btnChannelMute = new QipActionButton(QStringLiteral("Без звука"), _readOnlyBanner);
	_btnChannelMute->setFixedWidth(120);
	connect(_btnChannelMute, &QPushButton::clicked, this, [this] {
		if (!_backend) return;
		const auto info = _backend->contact(_chat.peerId);
		_backend->setChatMuted(_chat.peerId, !info.isMuted);
	});
	roLay->addWidget(_btnChannelMute);
	_readOnlyBanner->setVisible(false);
	lowerLay->addWidget(_readOnlyBanner);

	splitter->addWidget(lowerBox);
	splitter->setStretchFactor(0, 4);
	splitter->setStretchFactor(1, 1);
	splitter->setSizes({ 310, 95 });
	root->addWidget(splitter, 1);

	// 5. Bottom action bar (hidden in Compact Mode)
	_bottomBar = new QWidget(this);
	auto *botLay = new QHBoxLayout(_bottomBar);
	botLay->setContentsMargins(0, 2, 0, 0);
	botLay->setSpacing(4);

	auto *miniLogo = new QLabel(_bottomBar);
	miniLogo->setFixedSize(36, 30);
	miniLogo->setAlignment(Qt::AlignCenter);
	miniLogo->setStyleSheet(QStringLiteral("QLabel { background: #F8F8F8; border: 1px solid #C0C0C0; }"));
	miniLogo->setPixmap(Theme::iconPixmap(Theme::IconId::AppLogoLarge, 26));
	botLay->addWidget(miniLogo);

	_closeButton = new QipActionButton(QStringLiteral("Закрыть"), _bottomBar);
	_closeButton->setFixedWidth(84);
	_closeButton->setIcon(Theme::icon(Theme::IconId::CloseBtn));
	connect(_closeButton, &QPushButton::clicked, this, [this] { Q_EMIT closeRequested(_chat); });
	botLay->addWidget(_closeButton);

	// Replaced duplicate UserInfo button with Attach Photo / File button!
	_btnAttach = new QipToolButton(_bottomBar);
	_btnAttach->setIcon(Theme::icon(Theme::IconId::AddContact));
	_btnAttach->setToolTip(QStringLiteral("Прикрепить фото или файл"));
	connect(_btnAttach, &QToolButton::clicked, this, &ChatPaneWidget::showAttachMenu);
	botLay->addWidget(_btnAttach);

	auto *btnQuickPrefs = new QipToolButton(_bottomBar);
	btnQuickPrefs->setIcon(Theme::icon(Theme::IconId::Preferences));
	btnQuickPrefs->setToolTip(QStringLiteral("Настройки 2kGram"));
	connect(btnQuickPrefs, &QToolButton::clicked, this, &ChatPaneWidget::preferencesRequested);
	botLay->addWidget(btnQuickPrefs);

	auto *btnQuickMode = new QipToolButton(_bottomBar);
	btnQuickMode->setIcon(Theme::icon(Theme::IconId::ModeToggle));
	btnQuickMode->setToolTip(QStringLiteral("Переключить Вкладки / Отдельные окна"));
	connect(btnQuickMode, &QToolButton::clicked, this, &ChatPaneWidget::toggleWindowModeRequested);
	botLay->addWidget(btnQuickMode);

	botLay->addStretch(1);

	_sendButton = new QipActionButton(QStringLiteral("Отправить"), _bottomBar);
	_sendButton->setFixedWidth(92);
	_sendButton->setIcon(Theme::icon(Theme::IconId::SendBtn));
	_sendButton->setToolTip(QStringLiteral("Отправить сообщение (Enter)"));
	connect(_sendButton, &QPushButton::clicked, this, &ChatPaneWidget::sendCurrentInput);
	botLay->addWidget(_sendButton);

	root->addWidget(_bottomBar);
}

void ChatPaneWidget::setCompactMode(bool compact) {
	_compact = compact;
	_topHeader->setVisible(!compact);
	_bottomBar->setVisible(!compact);
	_btnCompactToggle->setChecked(compact);
}

void ChatPaneWidget::setSendOnEnter(bool sendOnEnter) {
	_sendOnEnter = sendOnEnter;
	if (_sendButton) {
		_sendButton->setToolTip(_sendOnEnter
			? QStringLiteral("Отправить сообщение (Enter; Shift+Enter — новая строка)")
			: QStringLiteral("Отправить сообщение (Ctrl+Enter; Enter — новая строка)"));
	}
}

void ChatPaneWidget::setSmileyManager(SmileyManager *smilies) {
	if (_smilies == smilies) return;
	if (_smilies) {
		updateAnimatorAttachment(false);
		disconnect(_smilies, nullptr, this, nullptr);
	}
	_smilies = smilies;
	if (_smilies) {
		connect(_smilies, &SmileyManager::frameTick, this, &ChatPaneWidget::onSmileyFrameTick);
		connect(_smilies, &SmileyManager::packReloaded, this, [this] {
			reloadMessages();
		});
	}
	reloadMessages();
}

void ChatPaneWidget::setSmileyOptions(bool convertOnSend, bool renderUnicodeAsKolobok) {
	const bool changedRender = (_renderEmojiAsKolobok != renderUnicodeAsKolobok);
	_convertSmiliesToEmojiOnSend = convertOnSend;
	_renderEmojiAsKolobok = renderUnicodeAsKolobok;
	if (changedRender) {
		reloadMessages();
	}
}

void ChatPaneWidget::updateAnimatorAttachment(bool wantActive) {
	if (!_smilies || _animatorAcquired == wantActive) return;
	_animatorAcquired = wantActive;
	if (wantActive) {
		_smilies->acquireAnimator();
	} else {
		_smilies->releaseAnimator();
	}
}

void ChatPaneWidget::onSmileyFrameTick(const QSet<QString> &changedIds) {
	if (!_smilies || !_historyView || !isVisible() || _activeSmileyIds.isEmpty()) {
		return;
	}
	auto *doc = _historyView->document();
	if (!doc) return;
	bool anyUpdated = false;
	for (const QString &id : changedIds) {
		if (_activeSmileyIds.contains(id)) {
			const QImage img = _smilies->currentImage(id);
			if (!img.isNull()) {
				doc->addResource(QTextDocument::ImageResource, QUrl(SmileyManager::resourceUri(id)), img);
				anyUpdated = true;
			}
		}
	}
	if (anyUpdated) {
		_historyView->viewport()->update();
	}
}

void ChatPaneWidget::setWindowModeIcon(ChatWindowMode mode) {
	_btnModeToggle->setChecked(mode == ChatWindowMode::Tabbed);
}

void ChatPaneWidget::updateHeader() {
	if (!_backend) return;
	const auto info = _backend->contact(_chat.peerId);
	const QString title = _chat.isTopic() ? _backend->chatTitle(_chat) : info.displayName;
	_nameField->setText(title);
	_handleField->setText(info.username.isEmpty() ? QString::number(_chat.peerId) : info.username);

	if (!info.avatar.isNull()) {
		_avatarLabel->setPixmap(QPixmap::fromImage(
			info.avatar.scaled(38, 38, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation)));
	} else {
		_avatarLabel->setPixmap(Theme::iconPixmap(Theme::IconId::AppLogoLarge, 36));
	}

	QString statusLine = info.statusText.isEmpty() ? Theme::statusLabelRu(info.status) : info.statusText;
	if (info.kind == ContactKind::Group && info.membersCount > 0) {
		statusLine = info.onlineCount > 0
			? QStringLiteral("%1 участников, %2 в сети").arg(info.membersCount).arg(info.onlineCount)
			: QStringLiteral("%1 участников").arg(info.membersCount);
	} else if (info.kind == ContactKind::Channel && info.membersCount > 0) {
		statusLine = QStringLiteral("Канал • %1 подписчиков").arg(info.membersCount);
	}
	_statusLine->setText(statusLine);

	if (!info.typingText.isEmpty()) {
		_typingBar->setText(info.typingText);
	} else if (info.isTyping) {
		_typingBar->setText(QStringLiteral("%1 печатает...").arg(info.displayName));
	} else {
		_typingBar->setText(QStringLiteral("..."));
	}

	// Read-only channel toggle
	const bool ro = info.isReadOnlyChannel;
	_inputContainer->setVisible(!ro);
	_readOnlyBanner->setVisible(ro);
	_btnAttach->setEnabled(!ro);
	_sendButton->setEnabled(!ro);
	_btnSmiley->setEnabled(!ro);
	if (_btnQuote) _btnQuote->setEnabled(!ro);
	if (ro) {
		clearPendingReply();
		clearPendingAttachments();
	}
	if (ro && _btnChannelMute) {
		_btnChannelMute->setText(info.isMuted ? QStringLiteral("Вкл. звук") : QStringLiteral("Без звука"));
		_btnChannelMute->setIcon(Theme::icon(info.isMuted ? Theme::IconId::SoundToggle : Theme::IconId::SoundMuted));
	}
}

void ChatPaneWidget::refreshTopicSelector() {
	if (!_backend || !_topicCombo) return;
	const auto info = _backend->contact(_chat.peerId);
	if (!info.isForum) {
		_topicCombo->setVisible(false);
		return;
	}
	const auto topics = _backend->topics(_chat.peerId);
	if (topics.isEmpty()) {
		_backend->requestTopics(_chat.peerId);
		_topicCombo->setVisible(false);
		return;
	}

	_updatingTopicCombo = true;
	_topicCombo->clear();
	int curIdx = -1;
	for (int i = 0; i < topics.size(); ++i) {
		const auto &t = topics[i];
		const QString label = t.unreadCount > 0
			? QStringLiteral("# %1 (%2)").arg(t.title).arg(t.unreadCount)
			: QStringLiteral("# %1").arg(t.title);
		_topicCombo->addItem(label, QVariant::fromValue<qlonglong>(t.topicRootId));
		if (t.topicRootId == _chat.topicRootId) {
			curIdx = i;
		}
	}
	if (curIdx >= 0) {
		_topicCombo->setCurrentIndex(curIdx);
	}
	_topicCombo->setVisible(true);
	_updatingTopicCombo = false;
}

void ChatPaneWidget::setTypingText(const QString &text) {
	_typingBar->setText(text.isEmpty() ? QStringLiteral("...") : text);
}

void ChatPaneWidget::focusInput() {
	if (_inputEdit && _inputEdit->isVisible()) {
		_inputEdit->setFocus();
	}
}

namespace {

bool messageStructurallyEqual(const MessageItem &a, const MessageItem &b) {
	if (a.id != b.id
		|| a.text != b.text
		|| a.isDeleted != b.isDeleted
		|| a.isEdited != b.isEdited
		|| a.isVoicePlaying != b.isVoicePlaying
		|| a.voiceProgressText != b.voiceProgressText
		|| a.attachmentKind != b.attachmentKind
		|| a.attachmentTitle != b.attachmentTitle
		|| a.attachmentMeta != b.attachmentMeta
		|| a.thumbnailSize != b.thumbnailSize
		|| a.reactions.size() != b.reactions.size()
		|| a.entities.size() != b.entities.size()) {
		return false;
	}
	for (int i = 0; i < a.reactions.size(); ++i) {
		if (a.reactions.at(i).emoji != b.reactions.at(i).emoji
			|| a.reactions.at(i).count != b.reactions.at(i).count
			|| a.reactions.at(i).chosen != b.reactions.at(i).chosen) {
			return false;
		}
	}
	return true;
}

} // namespace

bool ChatPaneWidget::findMessageBlockTopY(MessageKey msgId, qreal *topYOut) const {
	if (!_historyView || msgId == 0) return false;
	auto *doc = _historyView->document();
	auto *layout = doc ? doc->documentLayout() : nullptr;
	if (!doc || !layout) return false;
	const QString targetName = QStringLiteral("msg_%1").arg(msgId);
	for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
		for (auto it = block.begin(); !it.atEnd(); ++it) {
			const QTextFragment frag = it.fragment();
			if (frag.isValid() && frag.charFormat().anchorNames().contains(targetName)) {
				if (topYOut) {
					*topYOut = layout->blockBoundingRect(block).top();
				}
				return true;
			}
		}
	}
	return false;
}

bool ChatPaneWidget::findTopVisibleMessageAnchor(MessageKey *msgIdOut, qreal *viewportOffsetOut) const {
	if (!_historyView) return false;
	auto *sb = _historyView->verticalScrollBar();
	const qreal scrollY = sb ? sb->value() : 0.0;
	const QTextCursor topCur = _historyView->cursorForPosition(QPoint(6, 6));
	MessageKey anchorId = messageIdAtDocPosition(topCur.position());
	if (anchorId == 0 && !_renderedOrder.isEmpty()) {
		anchorId = _renderedOrder.first();
	}
	qreal blockTop = 0.0;
	if (anchorId != 0 && findMessageBlockTopY(anchorId, &blockTop)) {
		if (msgIdOut) *msgIdOut = anchorId;
		if (viewportOffsetOut) *viewportOffsetOut = blockTop - scrollY;
		return true;
	}
	return false;
}

void ChatPaneWidget::setLoadingOlderIndicatorVisible(bool visible) {
	if (!_loadingOlderLabel || !_historyView) return;
	if (visible) {
		_loadingOlderLabel->adjustSize();
		const QSize vp = _historyView->viewport()->size();
		const int x = qMax(6, (vp.width() - _loadingOlderLabel->width()) / 2);
		_loadingOlderLabel->move(x, 6);
		_loadingOlderLabel->show();
		_loadingOlderLabel->raise();
	} else {
		_loadingOlderLabel->hide();
	}
}

void ChatPaneWidget::reloadMessages() {
	if (!_backend) {
		_historyView->clear();
		_renderedMessages.clear();
		_renderedOrder.clear();
		setLoadingOlderIndicatorVisible(false);
		return;
	}

	setLoadingOlderIndicatorVisible(_backend->isLoadingOlderMessages(_chat));

	const auto msgs = _backend->messages(_chat);
	auto *sb = _historyView->verticalScrollBar();
	const bool wasEmpty = _historyView->document()->isEmpty() || _renderedOrder.isEmpty();
	const int prevVal = sb ? sb->value() : 0;
	const int prevMax = sb ? sb->maximum() : 0;
	const int distFromBottom = qMax(0, prevMax - prevVal);
	const bool wasAtBottom = wasEmpty || _initialPinToBottom || !sb || prevMax <= 0 || distFromBottom <= 24;

	// Fast-path 1: nothing structurally changed (e.g. outbox read receipt or duplicate refresh)
	if (!wasEmpty && _pendingJumpMsgId == 0 && msgs.size() == _renderedOrder.size()) {
		bool same = true;
		for (int i = 0; i < msgs.size(); ++i) {
			if (msgs.at(i).id != _renderedOrder.at(i)) {
				same = false;
				break;
			}
			const auto it = _renderedMessages.constFind(msgs.at(i).id);
			if (it == _renderedMessages.constEnd() || !messageStructurallyEqual(it.value(), msgs.at(i))) {
				same = false;
				break;
			}
		}
		if (same) {
			// Still upgrade any newly arrived thumbnails in-place without rebuilding HTML
			bool anyThumb = false;
			if (auto *doc = _historyView->document()) {
				for (const auto &m : msgs) {
					if (!m.thumbnail.isNull()) {
						auto it = _renderedMessages.find(m.id);
						if (it != _renderedMessages.end()
							&& (it->thumbnail.isNull() || it->thumbnail.cacheKey() != m.thumbnail.cacheKey())) {
							it->thumbnail = m.thumbnail;
							doc->addResource(
								QTextDocument::ImageResource,
								QUrl(QStringLiteral("gram2k-thumb://%1").arg(m.id)),
								m.thumbnail);
							anyThumb = true;
						}
					}
				}
			}
			if (anyThumb) {
				_historyView->viewport()->update();
			}
			return;
		}
	}

	// Fast-path 2: only 1..8 brand new messages appended at the bottom — append incrementally!
	if (!wasEmpty && _pendingJumpMsgId == 0 && msgs.size() > _renderedOrder.size()
		&& (msgs.size() - _renderedOrder.size()) <= 8) {
		bool prefixMatches = true;
		for (int i = 0; i < _renderedOrder.size(); ++i) {
			if (msgs.at(i).id != _renderedOrder.at(i)) {
				prefixMatches = false;
				break;
			}
			const auto it = _renderedMessages.constFind(msgs.at(i).id);
			if (it == _renderedMessages.constEnd() || !messageStructurallyEqual(it.value(), msgs.at(i))) {
				prefixMatches = false;
				break;
			}
		}
		if (prefixMatches) {
			_reloadingHistory = true;
			const int oldCount = _renderedOrder.size();
			for (int i = oldCount; i < msgs.size(); ++i) {
				const auto &m = msgs.at(i);
				_renderedMessages.insert(m.id, m);
				_renderedOrder.append(m.id);
				appendMessageHtml(m);
			}
			if (sb) {
				sb->setValue(wasAtBottom ? sb->maximum() : qMin(prevVal, sb->maximum()));
			}
			_reloadingHistory = false;
			repositionScrollDownButton();
			updateScrollDownButtonVisibility();
			return;
		}
	}

	// Capture exact top-visible message anchor BEFORE rebuilding HTML
	MessageKey anchorMsgId = 0;
	qreal anchorViewportOffset = 0.0;
	const bool hasAnchor = !wasEmpty && findTopVisibleMessageAnchor(&anchorMsgId, &anchorViewportOffset);

	_reloadingHistory = true;
	_userScrolledDuringRestore = false;
	_historyView->setUpdatesEnabled(false);
	_historyView->clear();

	_renderedMessages.clear();
	_renderedOrder.clear();
	_renderedOrder.reserve(msgs.size());
	_activeSmileyIds.clear();
	MessageKey newOldestId = 0;
	for (const auto &m : msgs) {
		_renderedMessages.insert(m.id, m);
		_renderedOrder.append(m.id);
		if (m.id > 0 && (newOldestId == 0 || m.id < newOldestId)) {
			newOldestId = m.id;
		}
	}
	const bool prependedOlder = (!wasEmpty && _lastOldestMsgId != 0 && newOldestId != 0 && newOldestId < _lastOldestMsgId);
	if (newOldestId != 0) {
		_lastOldestMsgId = newOldestId;
	}

	QString fullHtml;
	fullHtml.reserve(msgs.size() * 512);
	for (const auto &msg : msgs) {
		const bool isHighlighted = (_highlightedMsgId != 0 && msg.id == _highlightedMsgId);
		fullHtml += MessageRenderer::renderMessageHtml(
			_historyView->document(),
			msg,
			false,
			isHighlighted,
			_smilies,
			_renderEmojiAsKolobok,
			&_activeSmileyIds);
	}
	_historyView->setHtml(fullHtml);
	updateAnimatorAttachment(isVisible() && !_activeSmileyIds.isEmpty());
	// Force synchronous document layout so blockBoundingRect & scrollbar maximum are exact.
	if (auto *doc = _historyView->document()) {
		doc->setTextWidth(_historyView->viewport()->width());
		if (auto *layout = doc->documentLayout()) {
			(void)layout->documentSize();
		}
	}

	auto restoreAnchorPosition = [this, hasAnchor, anchorMsgId, anchorViewportOffset, distFromBottom]() {
		auto *bar = _historyView ? _historyView->verticalScrollBar() : nullptr;
		if (!bar) return;
		qreal newTopY = 0.0;
		if (hasAnchor && findMessageBlockTopY(anchorMsgId, &newTopY)) {
			bar->setValue(qBound(0, qRound(newTopY - anchorViewportOffset), bar->maximum()));
		} else {
			bar->setValue(qBound(0, bar->maximum() - distFromBottom, bar->maximum()));
		}
	};

	if (_pendingJumpMsgId != 0 && _renderedMessages.contains(_pendingJumpMsgId)) {
		const QString anchor = QStringLiteral("msg_%1").arg(_pendingJumpMsgId);
		_historyView->scrollToAnchor(anchor);
		_pendingJumpMsgId = 0;
		_initialPinToBottom = false;
		_hasUserScrolled = true;
	} else if (sb) {
		const bool keepTopAnchor = prependedOlder && _hasUserScrolled && !wasAtBottom;
		if (keepTopAnchor) {
			restoreAnchorPosition();
			// Guard against Qt deferred scrollbar/viewport width adjustment right after setUpdatesEnabled(true)
			QTimer::singleShot(0, this, [this, restoreAnchorPosition]() {
				if (_userScrolledDuringRestore || _reloadingHistory) return;
				_reloadingHistory = true;
				restoreAnchorPosition();
				_reloadingHistory = false;
				updateScrollDownButtonVisibility();
			});
		} else if (wasAtBottom || !_hasUserScrolled || _initialPinToBottom) {
			sb->setValue(sb->maximum());
			// Guard against Qt deferred layout / viewport resize right after initial open or message growth
			QTimer::singleShot(0, this, [this]() {
				if (_hasUserScrolled || _reloadingHistory || _pendingJumpMsgId != 0 || !_historyView) return;
				if (auto *bar = _historyView->verticalScrollBar()) {
					_reloadingHistory = true;
					bar->setValue(bar->maximum());
					_reloadingHistory = false;
				}
				updateScrollDownButtonVisibility();
			});
		} else if (hasAnchor) {
			restoreAnchorPosition();
		} else {
			sb->setValue(qMin(prevVal, sb->maximum()));
		}
	}
	_historyView->setUpdatesEnabled(true);
	_reloadingHistory = false;
	repositionScrollDownButton();
	updateScrollDownButtonVisibility();
}

void ChatPaneWidget::jumpToMessage(MessageKey msgId) {
	if (msgId == 0) return;
	_initialPinToBottom = false;
	_hasUserScrolled = true;
	_highlightedMsgId = msgId;
	_pendingJumpMsgId = msgId;
	if (_renderedMessages.contains(msgId)) {
		reloadMessages();
	} else if (_backend) {
		_backend->loadMessagesAround(_chat, msgId);
	}
}

void ChatPaneWidget::setPendingReply(const ReplyQuote &reply) {
	_pendingReply = reply;
	updateReplyBanner();
}

void ChatPaneWidget::clearPendingReply() {
	if (!_pendingReply.isValid()) return;
	_pendingReply = ReplyQuote{};
	updateReplyBanner();
}

void ChatPaneWidget::updateReplyBanner() {
	if (!_replyBanner || !_replyBannerLabel) return;
	if (!_pendingReply.isValid()) {
		_replyBanner->setVisible(false);
		return;
	}
	const QString sender = _pendingReply.senderName.isEmpty()
		? QStringLiteral("сообщение")
		: _pendingReply.senderName.toHtmlEscaped();
	if (!_pendingReply.quoteText.trimmed().isEmpty()) {
		QString snippet = _pendingReply.quoteText.simplified();
		if (snippet.size() > 72) {
			snippet = snippet.left(72) + QStringLiteral("...");
		}
		_replyBannerLabel->setText(QStringLiteral("<b>Цитата и ответ • %1:</b> <i>«%2»</i>")
			.arg(sender, snippet.toHtmlEscaped()));
	} else {
		QString preview;
		const auto it = _renderedMessages.constFind(_pendingReply.replyToMsgId);
		if (it != _renderedMessages.constEnd()) {
			preview = !it->text.isEmpty() ? it->text.simplified() : it->attachmentTitle;
			if (preview.size() > 72) {
				preview = preview.left(72) + QStringLiteral("...");
			}
		}
		if (preview.isEmpty()) {
			_replyBannerLabel->setText(QStringLiteral("<b>Ответ • %1</b>").arg(sender));
		} else {
			_replyBannerLabel->setText(QStringLiteral("<b>Ответ • %1:</b> %2")
				.arg(sender, preview.toHtmlEscaped()));
		}
	}
	_replyBanner->setVisible(true);
}

MessageKey ChatPaneWidget::messageIdAtDocPosition(int docPos) const {
	if (!_historyView) return 0;
	auto *doc = _historyView->document();
	if (!doc) return 0;

	QTextBlock block = doc->findBlock(qBound(0, docPos, qMax(0, doc->characterCount() - 1)));
	while (block.isValid()) {
		for (auto it = block.begin(); !it.atEnd(); ++it) {
			const QTextFragment frag = it.fragment();
			if (!frag.isValid()) continue;
			const QStringList anchors = frag.charFormat().anchorNames();
			for (const QString &name : anchors) {
				if (name.startsWith(QStringLiteral("msg_"))) {
					bool ok = false;
					const MessageKey id = name.mid(4).toLongLong(&ok);
					if (ok && id != 0) {
						return id;
					}
				}
			}
		}
		block = block.previous();
	}
	return 0;
}

void ChatPaneWidget::quoteSelectionOrCursor(bool allowEmptyQuote) {
	if (!_historyView || !_inputEdit || !_inputEdit->isVisible()) return;
	const QTextCursor cur = _historyView->textCursor();
	QString selected = cur.selectedText();
	selected.replace(QChar(0x2029), QLatin1Char('\n'));
	selected = selected.trimmed();

	if (selected.isEmpty() && !allowEmptyQuote) {
		return;
	}

	MessageKey msgId = messageIdAtDocPosition(cur.hasSelection() ? cur.selectionStart() : cur.position());
	if (msgId == 0 && !selected.isEmpty()) {
		for (auto it = _renderedMessages.constBegin(); it != _renderedMessages.constEnd(); ++it) {
			if (!it->text.isEmpty() && it->text.contains(selected)) {
				msgId = it.key();
				break;
			}
		}
	}
	if (msgId == 0) {
		return;
	}

	ReplyQuote rq;
	rq.replyToMsgId = msgId;
	const auto it = _renderedMessages.constFind(msgId);
	if (it != _renderedMessages.constEnd()) {
		rq.senderName = it->senderName;
		if (!selected.isEmpty()) {
			int offset = it->text.indexOf(selected);
			if (offset < 0 && selected.contains(QLatin1Char('\n'))) {
				// User may have dragged selection from the "Name (time)" header line into the body.
				const QString afterFirstLine = selected.mid(selected.indexOf(QLatin1Char('\n')) + 1).trimmed();
				if (!afterFirstLine.isEmpty()) {
					const int altOffset = it->text.indexOf(afterFirstLine);
					if (altOffset >= 0) {
						selected = afterFirstLine;
						offset = altOffset;
					}
				}
			}
			rq.quoteText = selected.left(1024);
			rq.quoteOffset = qMax(0, offset);
		}
	} else if (!selected.isEmpty()) {
		rq.quoteText = selected.left(1024);
	}

	setPendingReply(rq);
	_inputEdit->setFocus();
}

void ChatPaneWidget::showHistoryContextMenu(const QPoint &pos) {
	if (!_historyView) return;
	const QTextCursor cur = _historyView->textCursor();
	const bool hasSel = cur.hasSelection() && !cur.selectedText().trimmed().isEmpty();
	const QTextCursor atClick = _historyView->cursorForPosition(pos);
	const QString anchorHref = _historyView->anchorAt(pos);

	MessageKey mediaMsgId = 0;
	if (anchorHref.startsWith(QStringLiteral("gram2k://media/"))
		|| anchorHref.startsWith(QStringLiteral("gram2k://voice/"))) {
		const QUrl u(anchorHref);
		bool ok = false;
		const MessageKey parsed = u.path().mid(1).toLongLong(&ok);
		if (ok && parsed != 0) {
			mediaMsgId = parsed;
		}
	}

	const MessageKey clickMsgId = (mediaMsgId != 0)
		? mediaMsgId
		: (hasSel
			? messageIdAtDocPosition(cur.selectionStart())
			: messageIdAtDocPosition(atClick.position()));
	const bool writable = _inputEdit && _inputEdit->isVisible();
	const auto msgIt = _renderedMessages.constFind(clickMsgId);
	const bool hasMedia = (msgIt != _renderedMessages.constEnd())
		&& (msgIt->attachmentKind != AttachmentKind::None);
	const bool isHttpLink = anchorHref.startsWith(QStringLiteral("http://"))
		|| anchorHref.startsWith(QStringLiteral("https://"));

	QMenu menu(this);
	menu.setStyleSheet(Theme::popupMenuStyleSheet());

	QAction *actCopyCode = nullptr;
	QAction *actMediaOpen = nullptr;
	QAction *actMediaSaveAs = nullptr;
	QAction *actMediaShowFolder = nullptr;
	QAction *actOpenUrl = nullptr;
	QAction *actCopyUrl = nullptr;

	const QString copySnippet = anchorHref.startsWith(QStringLiteral("gram2k://copy/"))
		? MessageRenderer::resolveCopySnippet(QUrl(anchorHref), _renderedMessages)
		: QString();
	if (!copySnippet.isEmpty()) {
		actCopyCode = menu.addAction(Theme::icon(Theme::IconId::Quote), QStringLiteral("Копировать код"));
		menu.addSeparator();
	}

	if (hasMedia && _backend) {
		if (msgIt->attachmentKind == AttachmentKind::Voice) {
			actMediaOpen = menu.addAction(
				Theme::icon(Theme::IconId::SoundToggle),
				msgIt->isVoicePlaying ? QStringLiteral("Пауза") : QStringLiteral("Воспроизвести"));
		} else {
			actMediaOpen = menu.addAction(Theme::icon(Theme::IconId::UserInfo), QStringLiteral("Открыть"));
		}
		actMediaSaveAs = menu.addAction(Theme::icon(Theme::IconId::SaveChat), QStringLiteral("Сохранить как..."));
		const QString localPath = _backend->mediaLocalFilePath(_chat, clickMsgId);
		actMediaShowFolder = menu.addAction(Theme::icon(Theme::IconId::GroupsToggle), QStringLiteral("Показать на диске"));
		actMediaShowFolder->setEnabled(!localPath.isEmpty());
		menu.addSeparator();
	} else if (isHttpLink) {
		actOpenUrl = menu.addAction(Theme::icon(Theme::IconId::Search), QStringLiteral("Открыть в браузере"));
		actCopyUrl = menu.addAction(Theme::icon(Theme::IconId::Quote), QStringLiteral("Копировать ссылку"));
		menu.addSeparator();
	}

	QAction *actQuoteReply = nullptr;
	QAction *actReply = nullptr;
	if (writable && hasSel && clickMsgId != 0) {
		actQuoteReply = menu.addAction(Theme::icon(Theme::IconId::Quote), QStringLiteral("Цитировать и ответить"));
	}
	if (writable && clickMsgId != 0) {
		actReply = menu.addAction(Theme::icon(Theme::IconId::SendBtn), QStringLiteral("Ответить на сообщение"));
	}
	if (actQuoteReply || actReply) {
		menu.addSeparator();
	}
	QAction *actCopy = menu.addAction(QStringLiteral("Копировать"));
	actCopy->setEnabled(hasSel);
	QAction *actSelectAll = menu.addAction(QStringLiteral("Выделить всё"));

	QAction *chosen = menu.exec(_historyView->viewport()->mapToGlobal(pos));
	if (!chosen) return;

	if (chosen == actCopyCode && !copySnippet.isEmpty()) {
		if (auto *cb = QApplication::clipboard()) {
			cb->setText(copySnippet);
		}
		showCopyToast();
	} else if (chosen == actMediaOpen && _backend) {
		if (msgIt->attachmentKind == AttachmentKind::Voice) {
			_backend->toggleVoicePlayback(_chat, clickMsgId);
		} else {
			_backend->openMedia(_chat, clickMsgId);
		}
	} else if (chosen == actMediaSaveAs && _backend) {
		const QString suggested = _backend->suggestedMediaFileName(_chat, clickMsgId);
		const QString baseDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
		const QString dest = QFileDialog::getSaveFileName(
			this,
			QStringLiteral("Сохранить как"),
			QDir(baseDir).filePath(suggested));
		if (!dest.isEmpty()) {
			_backend->saveMediaToFile(_chat, clickMsgId, dest);
		}
	} else if (chosen == actMediaShowFolder && _backend) {
		_backend->showMediaInFolder(_chat, clickMsgId);
	} else if (chosen == actOpenUrl) {
		QDesktopServices::openUrl(QUrl::fromUserInput(anchorHref));
	} else if (chosen == actCopyUrl) {
		if (auto *cb = QApplication::clipboard()) {
			cb->setText(anchorHref);
		}
	} else if (chosen == actQuoteReply) {
		quoteSelectionOrCursor(false);
	} else if (chosen == actReply) {
		ReplyQuote rq;
		rq.replyToMsgId = clickMsgId;
		if (msgIt != _renderedMessages.constEnd()) {
			rq.senderName = msgIt->senderName;
		}
		setPendingReply(rq);
		_inputEdit->setFocus();
	} else if (chosen == actCopy) {
		_historyView->copy();
	} else if (chosen == actSelectAll) {
		_historyView->selectAll();
	}
}

void ChatPaneWidget::appendMessageHtml(const MessageItem &msg) {
	const QString html = MessageRenderer::renderMessageHtml(
		_historyView->document(),
		msg,
		false,
		false,
		_smilies,
		_renderEmojiAsKolobok,
		&_activeSmileyIds);
	_historyView->append(html);
	updateAnimatorAttachment(isVisible() && !_activeSmileyIds.isEmpty());
	if (!_reloadingHistory) {
		auto cursor = _historyView->textCursor();
		cursor.movePosition(QTextCursor::End);
		_historyView->setTextCursor(cursor);
		updateScrollDownButtonVisibility();
	}
}

void ChatPaneWidget::repositionScrollDownButton() {
	if (_scrollDownBtn && _historyView) {
		const QSize vp = _historyView->viewport()->size();
		const int x = qMax(4, vp.width() - _scrollDownBtn->width() - 8);
		const int y = qMax(4, vp.height() - _scrollDownBtn->height() - 8);
		_scrollDownBtn->move(x, y);
		_scrollDownBtn->raise();
	}
	if (_loadingOlderLabel && _loadingOlderLabel->isVisible() && _historyView) {
		const QSize vp = _historyView->viewport()->size();
		const int x = qMax(6, (vp.width() - _loadingOlderLabel->width()) / 2);
		_loadingOlderLabel->move(x, 6);
		_loadingOlderLabel->raise();
	}
	if (_copyToastLabel && _copyToastLabel->isVisible() && _historyView) {
		const QSize vp = _historyView->viewport()->size();
		const int x = qMax(6, (vp.width() - _copyToastLabel->width()) / 2);
		const int y = qMax(6, vp.height() - _copyToastLabel->height() - 10);
		_copyToastLabel->move(x, y);
		_copyToastLabel->raise();
	}
}

void ChatPaneWidget::showCopyToast(const QString &text) {
	if (!_copyToastLabel || !_historyView) return;
	_copyToastLabel->setText(text);
	_copyToastLabel->adjustSize();
	const QSize vp = _historyView->viewport()->size();
	const int x = qMax(6, (vp.width() - _copyToastLabel->width()) / 2);
	const int y = qMax(6, vp.height() - _copyToastLabel->height() - 10);
	_copyToastLabel->move(x, y);
	_copyToastLabel->show();
	_copyToastLabel->raise();
	if (_copyToastTimer) {
		_copyToastTimer->start(1600);
	}
}

void ChatPaneWidget::updateScrollDownButtonVisibility() {
	if (!_scrollDownBtn || !_historyView) return;
	auto *sb = _historyView->verticalScrollBar();
	const bool showBtn = sb && sb->maximum() > 40 && (sb->maximum() - sb->value() > 48);
	if (showBtn) {
		repositionScrollDownButton();
		if (!_scrollDownBtn->isVisible()) {
			_scrollDownBtn->show();
		}
	} else if (_scrollDownBtn->isVisible()) {
		_scrollDownBtn->hide();
	}
}

void ChatPaneWidget::scrollToBottom() {
	if (!_historyView) return;
	_initialPinToBottom = false;
	_hasUserScrolled = false;
	if (auto *sb = _historyView->verticalScrollBar()) {
		_reloadingHistory = true;
		sb->setValue(sb->maximum());
		_reloadingHistory = false;
	}
	updateScrollDownButtonVisibility();
}

void ChatPaneWidget::showAttachMenu() {
	if (!_backend || !canAcceptAttachments()) return;
	QMenu menu(this);
	menu.setStyleSheet(Theme::popupMenuStyleSheet());
	menu.addAction(Theme::icon(Theme::IconId::DetailsHome), QStringLiteral("Прикрепить фото / видео..."), this, [this] {
		const QStringList files = QFileDialog::getOpenFileNames(
			this,
			QStringLiteral("Выберите фото или видео"),
			QString(),
			QStringLiteral("Медиа (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.mp4 *.mov *.mkv *.webm);;Все файлы (*.*)"));
		if (!files.isEmpty()) {
			stageFiles(files, true);
		}
	});
	menu.addAction(Theme::icon(Theme::IconId::SaveChat), QStringLiteral("Прикрепить файл / документ..."), this, [this] {
		const QStringList files = QFileDialog::getOpenFileNames(
			this,
			QStringLiteral("Выберите файл"),
			QString(),
			QStringLiteral("Все файлы (*.*)"));
		if (!files.isEmpty()) {
			stageFiles(files, false);
		}
	});
	menu.exec(_btnAttach->mapToGlobal(QPoint(0, -menu.sizeHint().height())));
}

bool ChatPaneWidget::canAcceptAttachments() const {
	return _backend && _inputContainer && !_inputContainer->isHidden();
}

void ChatPaneWidget::stageFiles(const QStringList &filePaths, std::optional<bool> preferCompress) {
	if (!canAcceptAttachments() || filePaths.isEmpty()) return;

	const bool wasEmpty = _pendingAttachments.isEmpty();
	bool allCompressible = true;
	int added = 0;

	for (const QString &path : filePaths) {
		if (_pendingAttachments.size() >= kMaxStagedAttachments) break;
		const QFileInfo fi(path);
		if (!fi.exists() || !fi.isFile()) continue;
		if (!isCompressibleMediaExt(fi.suffix())) {
			allCompressible = false;
		}
		_pendingAttachments.append(buildAttachmentFromFile(path));
		++added;
	}
	if (added == 0) return;

	if (preferCompress.has_value()) {
		_compressPendingMedia = *preferCompress;
	} else if (wasEmpty) {
		_compressPendingMedia = allCompressible;
	}
	updateAttachmentsStrip();
	focusInput();
}

void ChatPaneWidget::stagePendingAttachment(const PendingAttachment &attachment, std::optional<bool> preferCompress) {
	if (!canAcceptAttachments()) return;
	if (_pendingAttachments.size() >= kMaxStagedAttachments) return;
	const bool wasEmpty = _pendingAttachments.isEmpty();
	_pendingAttachments.append(attachment);
	if (preferCompress.has_value()) {
		_compressPendingMedia = *preferCompress;
	} else if (wasEmpty) {
		_compressPendingMedia = attachment.isImage;
	}
	updateAttachmentsStrip();
	focusInput();
}

void ChatPaneWidget::removePendingAttachmentAt(int index) {
	if (index < 0 || index >= _pendingAttachments.size()) return;
	_pendingAttachments.removeAt(index);
	updateAttachmentsStrip();
}

void ChatPaneWidget::clearPendingAttachments() {
	if (_pendingAttachments.isEmpty()) return;
	_pendingAttachments.clear();
	updateAttachmentsStrip();
}

void ChatPaneWidget::updateAttachmentsStrip() {
	if (!_attachStrip || !_attachChipsLayout) return;

	// Clear existing chip widgets while preserving trailing stretch item
	while (_attachChipsLayout->count() > 1) {
		QLayoutItem *item = _attachChipsLayout->takeAt(0);
		if (item) {
			if (QWidget *w = item->widget()) {
				w->deleteLater();
			}
			delete item;
		}
	}

	if (_pendingAttachments.isEmpty()) {
		_attachStrip->setVisible(false);
		return;
	}

	int mediaCount = 0;
	for (int i = 0; i < _pendingAttachments.size(); ++i) {
		const auto &att = _pendingAttachments.at(i);
		const QString ext = QFileInfo(att.displayName).suffix();
		const bool isMedia = att.isImage || isCompressibleMediaExt(ext);
		if (isMedia) {
			++mediaCount;
		}

		auto *chip = new QFrame(_attachChipsHost);
		chip->setStyleSheet(QStringLiteral(
			"QFrame { background: #FFFFFF; border: 1px solid #A8C4E0; border-radius: 2px; }"
		));
		chip->setFixedHeight(36);
		auto *cl = new QHBoxLayout(chip);
		cl->setContentsMargins(3, 2, 3, 2);
		cl->setSpacing(4);

		auto *iconLbl = new QLabel(chip);
		iconLbl->setFixedSize(30, 30);
		iconLbl->setAlignment(Qt::AlignCenter);
		iconLbl->setStyleSheet(QStringLiteral("QLabel { background: #F0F6FC; border: 1px solid #C8DCEF; }"));
		if (!att.thumbnail.isNull()) {
			iconLbl->setPixmap(QPixmap::fromImage(att.thumbnail));
		} else if (isMedia) {
			iconLbl->setPixmap(Theme::iconPixmap(Theme::IconId::DetailsHome, 16));
		} else {
			iconLbl->setPixmap(Theme::iconPixmap(Theme::IconId::SaveChat, 16));
		}
		cl->addWidget(iconLbl);

		auto *infoCol = new QVBoxLayout();
		infoCol->setContentsMargins(0, 0, 0, 0);
		infoCol->setSpacing(0);
		const QFontMetrics fm(Theme::uiFont(7));
		const QString elidedName = fm.elidedText(att.displayName, Qt::ElideMiddle, 118);
		auto *nameLbl = new QLabel(elidedName, chip);
		nameLbl->setToolTip(att.filePath.isEmpty() ? att.displayName : att.filePath);
		nameLbl->setStyleSheet(QStringLiteral(
			"QLabel { color: #0E2F54; font-family: 'Tahoma'; font-size: 7.5pt; font-weight: bold; background: transparent; border: none; }"
		));
		infoCol->addWidget(nameLbl);

		QString subText;
		if (!att.pastedImage.isNull()) {
			subText = QStringLiteral("%1×%2").arg(att.pastedImage.width()).arg(att.pastedImage.height());
		} else if (att.fileSize > 0) {
			subText = formatAttachmentBytes(att.fileSize);
		} else {
			subText = att.isImage ? QStringLiteral("Изображение") : QStringLiteral("Файл");
		}
		auto *subLbl = new QLabel(subText, chip);
		subLbl->setStyleSheet(QStringLiteral(
			"QLabel { color: #546E88; font-family: 'Tahoma'; font-size: 7pt; background: transparent; border: none; }"
		));
		infoCol->addWidget(subLbl);
		cl->addLayout(infoCol);

		auto *btnDel = new QipToolButton(chip);
		btnDel->setFixedSize(16, 16);
		btnDel->setIcon(Theme::icon(Theme::IconId::CloseBtn));
		btnDel->setToolTip(QStringLiteral("Убрать этот файл"));
		connect(btnDel, &QToolButton::clicked, this, [this, i] {
			removePendingAttachmentAt(i);
		});
		cl->addWidget(btnDel);

		_attachChipsLayout->insertWidget(i, chip);
	}

	const int count = _pendingAttachments.size();
	QString word = QStringLiteral("файлов");
	if (count % 10 == 1 && count % 100 != 11) {
		word = QStringLiteral("файл");
	} else if (count % 10 >= 2 && count % 10 <= 4 && (count % 100 < 12 || count % 100 > 14)) {
		word = QStringLiteral("файла");
	}
	_attachSummaryLabel->setText(QStringLiteral("Прикреплено: %1 %2").arg(count).arg(word));

	const bool showCompress = (mediaCount > 0);
	_cbCompressMedia->setVisible(showCompress);
	if (showCompress) {
		QSignalBlocker blocker(_cbCompressMedia);
		_cbCompressMedia->setChecked(_compressPendingMedia);
	}
	_attachStrip->setVisible(true);
}

void ChatPaneWidget::setDropOverlayVisible(bool visible) {
	if (!_dropOverlayLabel || !_inputEdit) return;
	if (visible) {
		_dropOverlayLabel->setGeometry(_inputEdit->rect());
		_dropOverlayLabel->show();
		_dropOverlayLabel->raise();
	} else {
		_dropOverlayLabel->hide();
	}
}

bool ChatPaneWidget::handleDragEnterOrMove(QDragMoveEvent *event) {
	if (!event || !canAcceptAttachments()) return false;
	if (hasAttachableMimeData(event->mimeData())) {
		event->acceptProposedAction();
		setDropOverlayVisible(true);
		return true;
	}
	return false;
}

bool ChatPaneWidget::handleDropMime(const QMimeData *mime) {
	setDropOverlayVisible(false);
	if (!mime || !canAcceptAttachments()) return false;
	const QStringList paths = extractLocalFilePaths(mime);
	if (!paths.isEmpty()) {
		stageFiles(paths, std::nullopt);
		return true;
	}
	if (const auto imgAtt = buildAttachmentFromClipboardImage(mime)) {
		stagePendingAttachment(*imgAtt, true);
		return true;
	}
	return false;
}

bool ChatPaneWidget::handleMimePaste(const QMimeData *mime) {
	if (!mime || !canAcceptAttachments()) return false;
	const QStringList paths = extractLocalFilePaths(mime);
	if (!paths.isEmpty()) {
		stageFiles(paths, std::nullopt);
		return true;
	}
	if (const auto imgAtt = buildAttachmentFromClipboardImage(mime)) {
		stagePendingAttachment(*imgAtt, true);
		return true;
	}
	return false;
}

void ChatPaneWidget::saveHistoryToFile() {
	if (!_backend) return;
	QString safeName = _backend->chatTitle(_chat);
	safeName.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), QStringLiteral("_"));
	const QString path = QFileDialog::getSaveFileName(
		this,
		QStringLiteral("Сохранить переписку"),
		QStringLiteral("%1_history.txt").arg(safeName.isEmpty() ? QStringLiteral("chat") : safeName),
		QStringLiteral("Text files (*.txt);;All files (*.*)"));
	if (path.isEmpty()) return;

	QFile f(path);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
		return;
	}
	QTextStream out(&f);
	for (const auto &m : _backend->messages(_chat)) {
		out << m.senderName << " (" << m.timestamp.toString(QStringLiteral("HH:mm:ss d/MM/yyyy")) << ")\n";
		if (!m.text.isEmpty()) {
			out << m.text << "\n";
		}
		if (m.attachmentKind != AttachmentKind::None) {
			out << "[" << m.attachmentTitle << "]\n";
		}
		out << "\n";
	}
}

void ChatPaneWidget::sendCurrentInput() {
	if (!_backend) return;
	QString text = _inputEdit->toPlainText().trimmed();
	if (text.isEmpty() && _pendingAttachments.isEmpty()) return;
	if (!text.isEmpty() && _convertSmiliesToEmojiOnSend && _smilies && _smilies->hasPack()) {
		text = MessageRenderer::transformOutsideCode(text, [this](const QString &part) {
			return _smilies->convertCodesToUnicodeEmoji(part);
		});
	}
	const ReplyQuote replyToSend = _pendingReply;
	clearPendingReply();
	if (!_pendingAttachments.isEmpty()) {
		const QVector<PendingAttachment> toSend = _pendingAttachments;
		const bool compress = _compressPendingMedia;
		clearPendingAttachments();
		_inputEdit->clear();
		_backend->sendAttachments(_chat, toSend, text, compress, replyToSend);
	} else {
		_backend->sendMessage(_chat, text, replyToSend);
		_inputEdit->clear();
	}
}

void ChatPaneWidget::showSmileyPopup() {
	if (!_btnSmiley || !_inputEdit || !_inputEdit->isVisible()) return;
	if (_smileyPopup) {
		_smileyPopup->deleteLater();
		_smileyPopup = nullptr;
	}
	auto *popup = new SmileyPickerPopup(_smilies, this);
	popup->setAttribute(Qt::WA_DeleteOnClose, true);
	connect(popup, &SmileyPickerPopup::smileySelected, this, [this](const QString &code, bool keepOpen) {
		QTextCursor cur = _inputEdit->textCursor();
		const int pos = cur.position();
		const QString existing = _inputEdit->toPlainText();
		const bool needLeadingSpace = (pos > 0 && !existing[pos - 1].isSpace());
		const QString insertStr = (needLeadingSpace ? QStringLiteral(" ") : QString()) + code + QLatin1Char(' ');
		_inputEdit->insertPlainText(insertStr);
		if (!keepOpen) {
			_inputEdit->setFocus();
		}
	});
	connect(popup, &SmileyPickerPopup::setupPackRequested, this, &ChatPaneWidget::setupPackRequested);
	_smileyPopup = popup;
	const QPoint topLeft = _btnSmiley->mapToGlobal(QPoint(0, -popup->height() - 2));
	popup->move(topLeft);
	popup->show();
}

void ChatPaneWidget::showEvent(QShowEvent *event) {
	QWidget::showEvent(event);
	updateAnimatorAttachment(!_activeSmileyIds.isEmpty());
	if (_initialPinToBottom && _pendingJumpMsgId == 0 && !_hasUserScrolled) {
		QTimer::singleShot(0, this, [this]() {
			if (!_historyView || _hasUserScrolled || _pendingJumpMsgId != 0) {
				_initialPinToBottom = false;
				return;
			}
			if (auto *doc = _historyView->document()) {
				const int vw = _historyView->viewport()->width();
				if (vw > 0) {
					doc->setTextWidth(vw);
					if (auto *layout = doc->documentLayout()) {
						(void)layout->documentSize();
					}
				}
			}
			if (auto *sb = _historyView->verticalScrollBar()) {
				_reloadingHistory = true;
				sb->setValue(sb->maximum());
				_reloadingHistory = false;
			}
			_initialPinToBottom = false;
			updateScrollDownButtonVisibility();
		});
	}
}

void ChatPaneWidget::hideEvent(QHideEvent *event) {
	QWidget::hideEvent(event);
	setDropOverlayVisible(false);
	updateAnimatorAttachment(false);
}

void ChatPaneWidget::resizeEvent(QResizeEvent *event) {
	QWidget::resizeEvent(event);
	if (_dropOverlayLabel && _dropOverlayLabel->isVisible() && _inputEdit) {
		_dropOverlayLabel->setGeometry(_inputEdit->rect());
	}
}

void ChatPaneWidget::dragEnterEvent(QDragEnterEvent *event) {
	if (handleDragEnterOrMove(event)) {
		return;
	}
	QWidget::dragEnterEvent(event);
}

void ChatPaneWidget::dragMoveEvent(QDragMoveEvent *event) {
	if (handleDragEnterOrMove(event)) {
		return;
	}
	QWidget::dragMoveEvent(event);
}

void ChatPaneWidget::dragLeaveEvent(QDragLeaveEvent *event) {
	setDropOverlayVisible(false);
	QWidget::dragLeaveEvent(event);
}

void ChatPaneWidget::dropEvent(QDropEvent *event) {
	if (event && handleDropMime(event->mimeData())) {
		event->acceptProposedAction();
		return;
	}
	setDropOverlayVisible(false);
	QWidget::dropEvent(event);
}

bool ChatPaneWidget::eventFilter(QObject *watched, QEvent *event) {
	const bool isDropTarget = (_historyView && (watched == _historyView || watched == _historyView->viewport()))
		|| (_inputEdit && (watched == _inputEdit || watched == _inputEdit->viewport()));
	if (isDropTarget) {
		if (event->type() == QEvent::DragEnter) {
			if (handleDragEnterOrMove(static_cast<QDragEnterEvent*>(event))) {
				return true;
			}
		} else if (event->type() == QEvent::DragMove) {
			if (handleDragEnterOrMove(static_cast<QDragMoveEvent*>(event))) {
				return true;
			}
		} else if (event->type() == QEvent::DragLeave) {
			setDropOverlayVisible(false);
		} else if (event->type() == QEvent::Drop) {
			auto *de = static_cast<QDropEvent*>(event);
			if (handleDropMime(de->mimeData())) {
				de->acceptProposedAction();
				return true;
			}
			setDropOverlayVisible(false);
		}
	}
	if (_historyView && watched == _historyView && event->type() == QEvent::KeyPress) {
		auto *ke = static_cast<QKeyEvent*>(event);
		if (ke->matches(QKeySequence::Paste) && canAcceptAttachments()) {
			if (const auto *cb = QGuiApplication::clipboard()) {
				if (handleMimePaste(cb->mimeData())) {
					return true;
				}
			}
		}
	}
	if (_historyView && watched == _historyView->viewport()) {
		if (event->type() == QEvent::Resize) {
			repositionScrollDownButton();
			if (_initialPinToBottom && _pendingJumpMsgId == 0 && !_hasUserScrolled) {
				if (auto *sb = _historyView->verticalScrollBar()) {
					_reloadingHistory = true;
					sb->setValue(sb->maximum());
					_reloadingHistory = false;
				}
			}
		} else if (event->type() == QEvent::Wheel) {
			auto *we = static_cast<QWheelEvent*>(event);
			if (we->angleDelta().y() > 0) {
				_initialPinToBottom = false;
				_hasUserScrolled = true;
			}
		} else if (event->type() == QEvent::MouseButtonPress) {
			if (window() && window()->isActiveWindow() && _backend) {
				_backend->markChatRead(_chat);
			}
		}
	}
	if (_historyView && watched == _historyView->verticalScrollBar()
		&& event->type() == QEvent::MouseButtonPress) {
		_initialPinToBottom = false;
		_hasUserScrolled = true;
	}
	if (watched == _avatarLabel && event->type() == QEvent::MouseButtonRelease) {
		Q_EMIT userDetailsRequested(_chat.peerId);
		return true;
	}
	if (watched == _inputEdit && event->type() == QEvent::Resize) {
		if (_dropOverlayLabel && _dropOverlayLabel->isVisible()) {
			_dropOverlayLabel->setGeometry(_inputEdit->rect());
		}
	}
	if (watched == _inputEdit && (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::FocusIn)) {
		if (window() && window()->isActiveWindow() && _backend) {
			_backend->markChatRead(_chat);
		}
	}
	if (watched == _inputEdit && event->type() == QEvent::KeyPress) {
		auto *ke = static_cast<QKeyEvent*>(event);
		if (ke->key() == Qt::Key_Escape) {
			if (_pendingReply.isValid()) {
				clearPendingReply();
				return true;
			}
			if (!_pendingAttachments.isEmpty()) {
				clearPendingAttachments();
				return true;
			}
		}
		const bool isEnter = (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter);
		if (isEnter) {
			const auto mods = ke->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
			if (_sendOnEnter) {
				if (mods == Qt::NoModifier) {
					sendCurrentInput();
					return true;
				}
				if (mods == Qt::ControlModifier) {
					_inputEdit->insertPlainText(QStringLiteral("\n"));
					return true;
				}
			} else if (mods & Qt::ControlModifier) {
				sendCurrentInput();
				return true;
			}
		}
	}
	return QWidget::eventFilter(watched, event);
}

// --- ChatWindow ---

ChatWindow::ChatWindow(IShellBackend *backend, ChatWindowMode mode, QWidget *parent)
: QWidget(parent, Qt::Window)
, _backend(backend)
, _mode(mode) {
	setObjectName(QStringLiteral("Gram2kChatWindow"));
	setAcceptDrops(true);
	setWindowIcon(Theme::appWindowIcon());
	resize(560, 440);
	setMinimumSize(360, 260);
	setStyleSheet(QStringLiteral("QWidget#Gram2kChatWindow { background: #F0F0F0; color: #000000; }"));
	Theme::forceLightTitleBar(this);

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(0, 0, 0, 0);
	root->setSpacing(0);

	_tabBar = new QipChatTabBar(this);
	_tabBar->setVisible(_mode == ChatWindowMode::Tabbed);
	connect(_tabBar, &QipChatTabBar::tabSelected, this, &ChatWindow::addOrSelectChat);
	connect(_tabBar, &QipChatTabBar::tabCloseRequested, this, &ChatWindow::removeChat);
	root->addWidget(_tabBar);

	_stack = new QStackedWidget(this);
	root->addWidget(_stack, 1);

	auto *findShortcut = new QShortcut(QKeySequence::Find, this);
	findShortcut->setContext(Qt::WidgetWithChildrenShortcut);
	connect(findShortcut, &QShortcut::activated, this, [this] {
		if (_activeChat.isValid()) {
			Q_EMIT historySearchRequested(_activeChat.peerId);
		}
	});

	if (_backend) {
		connect(_backend, &IShellBackend::contactUpdated, this, [this](PeerKey) {
			rebuildTabBar();
			updateWindowTitle();
		});
		connect(_backend, &IShellBackend::topicsChanged, this, [this](PeerKey) {
			rebuildTabBar();
			updateWindowTitle();
		});
		auto autoMarkIfActive = [this](const ChatKey &key) {
			if (!_backend || !_activeChat.isValid()) return;
			if (!isVisible() || isMinimized() || !isActiveWindow()) return;
			const bool matches = (key == _activeChat)
				|| (key.peerId == _activeChat.peerId && !_activeChat.isTopic());
			if (matches) {
				_backend->markChatRead(_activeChat);
			}
		};
		connect(_backend, &IShellBackend::messageUpdated, this, [autoMarkIfActive](const ChatKey &key, const MessageItem &) {
			autoMarkIfActive(key);
		});
		connect(_backend, &IShellBackend::messageAdded, this, [autoMarkIfActive](const ChatKey &key, const MessageItem &msg) {
			if (!msg.outgoing) {
				autoMarkIfActive(key);
			}
		});
	}
}

void ChatWindow::setMode(ChatWindowMode mode) {
	_mode = mode;
	_tabBar->setVisible(_mode == ChatWindowMode::Tabbed);
	for (auto *pane : _panes) {
		pane->setWindowModeIcon(_mode);
	}
	rebuildTabBar();
	updateWindowTitle();
}

void ChatWindow::setCompactMode(bool compact) {
	if (_compact == compact) return;
	_compact = compact;
	for (auto *pane : _panes) {
		pane->setCompactMode(_compact);
	}
	Q_EMIT compactModeChanged(_compact);
}

void ChatWindow::setSendOnEnter(bool sendOnEnter) {
	_sendOnEnter = sendOnEnter;
	for (auto *pane : _panes) {
		pane->setSendOnEnter(_sendOnEnter);
	}
}

void ChatWindow::setSmileyManager(SmileyManager *smilies) {
	_smilies = smilies;
	for (auto *pane : _panes) {
		pane->setSmileyManager(_smilies);
	}
}

void ChatWindow::setSmileyOptions(bool convertOnSend, bool renderUnicodeAsKolobok) {
	_convertSmiliesToEmojiOnSend = convertOnSend;
	_renderEmojiAsKolobok = renderUnicodeAsKolobok;
	for (auto *pane : _panes) {
		pane->setSmileyOptions(_convertSmiliesToEmojiOnSend, _renderEmojiAsKolobok);
	}
}

void ChatWindow::resizeEvent(QResizeEvent *event) {
	QWidget::resizeEvent(event);
	if (isVisible() && !isMinimized() && !isMaximized()) {
		Q_EMIT windowResized(size());
	}
}

void ChatWindow::changeEvent(QEvent *event) {
	QWidget::changeEvent(event);
	if (event && event->type() == QEvent::ActivationChange
		&& isActiveWindow() && !isMinimized()
		&& _activeChat.isValid() && _backend) {
		_backend->markChatRead(_activeChat);
	}
}

void ChatWindow::dragEnterEvent(QDragEnterEvent *event) {
	if (event && hasAttachableMimeData(event->mimeData()) && activePane()) {
		event->acceptProposedAction();
		return;
	}
	QWidget::dragEnterEvent(event);
}

void ChatWindow::dragMoveEvent(QDragMoveEvent *event) {
	if (event && hasAttachableMimeData(event->mimeData()) && activePane()) {
		event->acceptProposedAction();
		return;
	}
	QWidget::dragMoveEvent(event);
}

void ChatWindow::dragLeaveEvent(QDragLeaveEvent *event) {
	QWidget::dragLeaveEvent(event);
}

void ChatWindow::dropEvent(QDropEvent *event) {
	if (event && activePane() && activePane()->handleMimePaste(event->mimeData())) {
		event->acceptProposedAction();
		return;
	}
	QWidget::dropEvent(event);
}

void ChatWindow::addOrSelectChat(const ChatKey &chat) {
	auto *pane = _panes.value(chat, nullptr);
	if (!pane) {
		pane = new ChatPaneWidget(chat, _backend, _stack);
		pane->setCompactMode(_compact);
		pane->setSendOnEnter(_sendOnEnter);
		pane->setSmileyOptions(_convertSmiliesToEmojiOnSend, _renderEmojiAsKolobok);
		pane->setSmileyManager(_smilies);
		pane->setWindowModeIcon(_mode);
		connect(pane, &ChatPaneWidget::closeRequested, this, &ChatWindow::removeChat);
		connect(pane, &ChatPaneWidget::userDetailsRequested, this, &ChatWindow::userDetailsRequested);
		connect(pane, &ChatPaneWidget::historyRequested, this, &ChatWindow::historyRequested);
		connect(pane, &ChatPaneWidget::preferencesRequested, this, &ChatWindow::preferencesRequested);
		connect(pane, &ChatPaneWidget::setupPackRequested, this, &ChatWindow::setupPackRequested);
		connect(pane, &ChatPaneWidget::switchTopicRequested, this, [this](const ChatKey &next) {
			if (_mode == ChatWindowMode::Tabbed) {
				addOrSelectChat(next);
			} else {
				Q_EMIT openChatRequested(next);
			}
		});
		connect(pane, &ChatPaneWidget::toggleWindowModeRequested, this, &ChatWindow::toggleWindowModeRequested);
		connect(pane, &ChatPaneWidget::toggleCompactModeRequested, this, [this] {
			setCompactMode(!_compact);
		});
		_panes.insert(chat, pane);
		_chatOrder.append(chat);
		_stack->addWidget(pane);
	}

	_activeChat = chat;
	_stack->setCurrentWidget(pane);
	if (_backend) {
		_backend->markChatRead(chat);
	}
	rebuildTabBar();
	updateWindowTitle();
	pane->focusInput();
}

void ChatWindow::jumpToMessage(const ChatKey &chat, MessageKey msgId) {
	addOrSelectChat(chat);
	if (auto *pane = _panes.value(chat, nullptr)) {
		pane->jumpToMessage(msgId);
	}
}

ChatPaneWidget *ChatWindow::activePane() const {
	return _panes.value(_activeChat, nullptr);
}

void ChatWindow::removeChat(const ChatKey &chat) {
	auto *pane = _panes.take(chat);
	if (!pane) return;
	_chatOrder.removeAll(chat);
	_stack->removeWidget(pane);
	pane->deleteLater();
	Q_EMIT chatClosed(chat);

	if (_chatOrder.isEmpty()) {
		close();
		return;
	}
	if (_activeChat == chat) {
		addOrSelectChat(_chatOrder.last());
	} else {
		rebuildTabBar();
		updateWindowTitle();
	}
}

void ChatWindow::rebuildTabBar() {
	if (_mode != ChatWindowMode::Tabbed || !_backend) {
		return;
	}
	QVector<QipChatTabBar::TabEntry> entries;
	for (const ChatKey &key : _chatOrder) {
		const auto c = _backend->contact(key.peerId);
		const QString title = _backend->chatTitle(key);
		bool unread = c.unreadCount > 0;
		if (key.isTopic()) {
			unread = false;
			for (const auto &t : _backend->topics(key.peerId)) {
				if (t.topicRootId == key.topicRootId) {
					unread = (t.unreadCount > 0);
					break;
				}
			}
		}
		entries.append({ key, title, c.status, unread });
	}
	_tabBar->setTabs(entries, _activeChat);
}

void ChatWindow::updateWindowTitle() {
	if (!_backend) return;
	const QString selfId = _backend->selfUinOrHandle();
	if (_mode == ChatWindowMode::Tabbed) {
		setWindowTitle(QStringLiteral("[%1] - Окно сообщений | User ID %1").arg(selfId));
		setWindowIcon(Theme::appWindowIcon());
	} else if (_activeChat.isValid()) {
		const auto c = _backend->contact(_activeChat.peerId);
		const QString title = _backend->chatTitle(_activeChat);
		const QString handle = c.username.isEmpty() ? QString::number(_activeChat.peerId) : c.username;
		setWindowTitle(QStringLiteral("%1 [%2] | %3").arg(title, handle, selfId));
		setWindowIcon(Theme::appWindowIcon());
	}
}

} // namespace Gram2k
