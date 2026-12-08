#include "2kgram/ui/message_history_dialog.h"

#include "2kgram/model/shell_backend.h"
#include "2kgram/packs/smiley_manager.h"
#include "2kgram/ui/chat_window.h"
#include "2kgram/ui/message_renderer.h"
#include "2kgram/ui/theme.h"
#include "2kgram/ui/widgets.h"

#include <QtCore/QDir>
#include <QtCore/QEvent>
#include <QtCore/QFile>
#include <QtCore/QRegularExpression>
#include <QtCore/QStandardPaths>
#include <QtCore/QTextStream>
#include <QtCore/QUrl>
#include <QtGui/QAbstractTextDocumentLayout>
#include <QtGui/QClipboard>
#include <QtGui/QDesktopServices>
#include <QtGui/QTextBlock>
#include <QtGui/QTextCursor>
#include <QtWidgets/QApplication>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QMenu>
#include <QtWidgets/QRadioButton>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QVBoxLayout>

namespace Gram2k {
namespace {

constexpr int kHistoryPeerRole = Qt::UserRole + 1;

} // namespace

MessageHistoryDialog::MessageHistoryDialog(
	IShellBackend *backend,
	PeerKey initialPeer,
	QWidget *parent,
	const SmileyManager *smilies,
	bool renderUnicodeAsKolobok)
: QDialog(parent)
, _backend(backend)
, _smilies(smilies)
, _renderUnicodeAsKolobok(renderUnicodeAsKolobok)
, _currentPeer(initialPeer) {
	setupUi();
	populateContacts();

	if (_backend) {
		connect(_backend, &IShellBackend::messageUpdated, this, [this](const ChatKey &chat, const MessageItem &) {
			if (chat.peerId == _currentPeer && !chat.isTopic()) {
				reloadHistory();
			}
		});
		connect(_backend, &IShellBackend::messageAdded, this, [this](const ChatKey &chat, const MessageItem &) {
			if (chat.peerId == _currentPeer && !chat.isTopic()) {
				reloadHistory();
			}
		});
		connect(_backend, &IShellBackend::voicePlaybackStateChanged, this,
			[this](PeerKey peerId, MessageKey msgId, bool playing, const QString &progressText) {
				if (peerId != _currentPeer || !_historyView) return;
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

	if (_currentPeer != 0) {
		selectPeer(_currentPeer);
	} else if (_contactList->count() > 0) {
		_contactList->setCurrentRow(0);
	}
}

void MessageHistoryDialog::setupUi() {
	setWindowTitle(QStringLiteral("История сообщений"));
	setWindowIcon(Theme::icon(Theme::IconId::History));
	resize(660, 520);
	setMinimumSize(560, 400);
	setFont(Theme::uiFont(8, false));
	Theme::forceLightTitleBar(this);

	setStyleSheet(QStringLiteral(
		"QDialog { background: #F0F0F0; color: #000000; }"
		"QGroupBox { color: #000000; font-weight: bold; border: 1px solid #C0C0C0; margin-top: 8px; padding-top: 6px; }"
		"QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }"
		"QCheckBox, QRadioButton, QLabel { color: #000000; font-weight: normal; font-family: 'Tahoma'; font-size: 8pt; }"
		"QLineEdit { background: #FFFFFF; color: #000000; border: 1px solid #A0A0A0; padding: 2px 4px; font-family: 'Tahoma'; font-size: 8pt; }"
		"QListWidget { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #F7FBFF, stop:1 #E4F1FF); color: #000000; border: 1px solid #A0A0A0; font-family: 'Tahoma'; font-size: 8pt; }"
		"QListWidget::item { height: 20px; padding-left: 3px; }"
		"QListWidget::item:selected { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #C0D9F4, stop:1 #FFFFFF); color: #000000; border: 1px solid #357EC9; }"
	));

	auto *root = new QHBoxLayout(this);
	root->setContentsMargins(6, 6, 6, 6);
	root->setSpacing(6);

	// Left column: contact filter + contact list
	auto *leftCol = new QVBoxLayout();
	leftCol->setSpacing(4);

	_contactFilter = new QLineEdit(this);
	_contactFilter->setPlaceholderText(QStringLiteral("Найти контакт"));
	_contactFilter->setFixedWidth(190);
	connect(_contactFilter, &QLineEdit::textChanged, this, &MessageHistoryDialog::populateContacts);
	leftCol->addWidget(_contactFilter);

	_cbOnlyDeleted = new QCheckBox(QStringLiteral("Только удалённые (AyuGram)"), this);
	connect(_cbOnlyDeleted, &QCheckBox::toggled, this, &MessageHistoryDialog::reloadHistory);
	leftCol->addWidget(_cbOnlyDeleted);

	_contactList = new QListWidget(this);
	_contactList->setFixedWidth(190);
	_contactList->setIconSize(QSize(16, 16));
	_contactList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	_contactList->setTextElideMode(Qt::ElideRight);
	connect(_contactList, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *cur, QListWidgetItem *) {
		if (!cur) return;
		_currentPeer = static_cast<PeerKey>(cur->data(kHistoryPeerRole).toULongLong());
		_lastOldestMsgId = 0;
		_historyView->clear();
		reloadHistory();
	});
	leftCol->addWidget(_contactList, 1);
	root->addLayout(leftCol);

	// Right column: Search box + history viewer + bottom bar
	auto *rightCol = new QVBoxLayout();
	rightCol->setSpacing(6);

	auto *gbSearch = new QGroupBox(QStringLiteral("Поиск текста"), this);
	auto *searchLay = new QHBoxLayout(gbSearch);
	searchLay->setContentsMargins(8, 8, 8, 8);
	searchLay->setSpacing(10);

	auto *optsCol = new QVBoxLayout();
	optsCol->setSpacing(4);
	_cbWholeWord = new QCheckBox(QStringLiteral("Слово целиком"), gbSearch);
	_cbCaseSensitive = new QCheckBox(QStringLiteral("Учитывать регистр"), gbSearch);
	optsCol->addWidget(_cbWholeWord);
	optsCol->addWidget(_cbCaseSensitive);
	optsCol->addStretch(1);
	searchLay->addLayout(optsCol);

	auto *dirCol = new QVBoxLayout();
	dirCol->setSpacing(3);
	_rbUp = new QRadioButton(QStringLiteral("Вверх"), gbSearch);
	_rbDown = new QRadioButton(QStringLiteral("Вниз"), gbSearch);
	_rbDown->setChecked(true);
	dirCol->addWidget(_rbUp);
	dirCol->addWidget(_rbDown);
	dirCol->addStretch(1);
	searchLay->addLayout(dirCol);

	auto *inpCol = new QVBoxLayout();
	inpCol->setSpacing(4);
	auto *inpRow = new QHBoxLayout();
	inpRow->setSpacing(4);
	_searchEdit = new QLineEdit(gbSearch);
	_searchEdit->setPlaceholderText(QStringLiteral("Поиск текста..."));
	connect(_searchEdit, &QLineEdit::returnPressed, this, &MessageHistoryDialog::findNext);
	inpRow->addWidget(_searchEdit, 1);

	auto *btnFind = new QipActionButton(QStringLiteral("Найти далее"), gbSearch);
	btnFind->setFixedWidth(96);
	btnFind->setIcon(Theme::icon(Theme::IconId::Search));
	connect(btnFind, &QPushButton::clicked, this, &MessageHistoryDialog::findNext);
	inpRow->addWidget(btnFind);
	inpCol->addLayout(inpRow);

	_searchStatus = new QLabel(QStringLiteral("Статус поиска"), gbSearch);
	_searchStatus->setFixedHeight(20);
	_searchStatus->setAlignment(Qt::AlignCenter);
	_searchStatus->setStyleSheet(QStringLiteral("QLabel { background: #EAEAEA; border: 1px solid #C0C0C0; color: #333333; }"));
	inpCol->addWidget(_searchStatus);

	searchLay->addLayout(inpCol, 1);
	rightCol->addWidget(gbSearch);

	_historyView = new QipGradientTextBrowser(this);
	_historyView->setOpenLinks(false);
	_historyView->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(_historyView, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
		MessageRenderer::handleAnchorClick(
			url,
			_backend,
			ChatKey{ _currentPeer, 0 },
			&_renderedMessages,
			[this](const QString &) {
				if (_searchStatus) {
					_searchStatus->setText(QStringLiteral("✓ Скопировано в буфер обмена"));
				}
			});
	});
	connect(_historyView, &QWidget::customContextMenuRequested, this, &MessageHistoryDialog::showHistoryContextMenu);
	_historyView->viewport()->installEventFilter(this);

	_scrollDownBtn = new QipScrollDownButton(_historyView->viewport());
	_scrollDownBtn->hide();
	connect(_scrollDownBtn, &QToolButton::clicked, this, &MessageHistoryDialog::scrollToBottom);

	if (auto *sb = _historyView->verticalScrollBar()) {
		connect(sb, &QScrollBar::valueChanged, this, [this](int value) {
			updateScrollDownButtonVisibility();
			if (_reloadingHistory || !_backend || _currentPeer == 0) return;
			const ChatKey key{ _currentPeer, 0 };
			auto *bar = _historyView->verticalScrollBar();
			if (bar && bar->maximum() > 0 && value <= 36
				&& _backend->hasMoreOlderMessages(key)
				&& !_backend->isLoadingOlderMessages(key)) {
				_backend->loadOlderMessages(key);
			}
		});
		connect(sb, &QScrollBar::rangeChanged, this, [this](int, int) {
			updateScrollDownButtonVisibility();
		});
	}

	rightCol->addWidget(_historyView, 1);

	// Bottom bar matching 02_message_history.png
	auto *bot = new QHBoxLayout();
	bot->setSpacing(6);

	auto *btnRefresh = new QipActionButton(QStringLiteral("Обновить"), this);
	btnRefresh->setFixedWidth(100);
	btnRefresh->setIcon(Theme::icon(Theme::IconId::OnlineFilter));
	connect(btnRefresh, &QPushButton::clicked, this, &MessageHistoryDialog::reloadHistory);
	bot->addWidget(btnRefresh);

	auto *btnSave = new QipActionButton(QStringLiteral("Сохранить как..."), this);
	btnSave->setFixedWidth(116);
	btnSave->setIcon(Theme::icon(Theme::IconId::SaveChat));
	connect(btnSave, &QPushButton::clicked, this, &MessageHistoryDialog::saveHistoryToFile);
	bot->addWidget(btnSave);

	auto *btnClear = new QipActionButton(QStringLiteral("Закрыть"), this);
	btnClear->setFixedWidth(88);
	btnClear->setIcon(Theme::icon(Theme::IconId::CloseBtn));
	connect(btnClear, &QPushButton::clicked, this, &QDialog::accept);
	bot->addWidget(btnClear);

	bot->addStretch(1);

	_countLabel = new QLabel(QStringLiteral("0"), this);
	_countLabel->setFixedSize(56, 22);
	_countLabel->setAlignment(Qt::AlignCenter);
	_countLabel->setStyleSheet(QStringLiteral("QLabel { background: #EAEAEA; border: 1px solid #B0B0B0; color: #000000; }"));
	bot->addWidget(_countLabel);

	rightCol->addLayout(bot);
	root->addLayout(rightCol, 1);
}

void MessageHistoryDialog::populateContacts() {
	_contactList->clear();
	if (!_backend) return;

	const QString filter = _contactFilter->text().trimmed();
	for (const auto &c : _backend->contacts()) {
		if (!filter.isEmpty()
			&& !c.displayName.contains(filter, Qt::CaseInsensitive)
			&& !c.username.contains(filter, Qt::CaseInsensitive)) {
			continue;
		}
		const QString label = c.username.isEmpty()
			? c.displayName
			: QStringLiteral("%1 (%2)").arg(c.displayName, c.username);
		auto *item = new QListWidgetItem(Theme::icon(Theme::statusIconId(c.status)), label);
		item->setData(kHistoryPeerRole, QVariant::fromValue<qulonglong>(c.peerId));
		_contactList->addItem(item);
	}
}

void MessageHistoryDialog::selectPeer(PeerKey peerId) {
	for (int i = 0; i < _contactList->count(); ++i) {
		if (static_cast<PeerKey>(_contactList->item(i)->data(kHistoryPeerRole).toULongLong()) == peerId) {
			_contactList->setCurrentRow(i);
			return;
		}
	}
}

void MessageHistoryDialog::reloadHistory() {
	auto *sb = _historyView->verticalScrollBar();
	const bool wasEmpty = _historyView->document()->isEmpty();
	const int prevVal = sb ? sb->value() : 0;
	const int prevMax = sb ? sb->maximum() : 0;
	const int distFromBottom = qMax(0, prevMax - prevVal);
	const bool wasAtBottom = wasEmpty || !sb || (distFromBottom <= 24);

	_reloadingHistory = true;
	_historyView->setUpdatesEnabled(false);
	_historyView->clear();
	_renderedMessages.clear();
	if (!_backend || _currentPeer == 0) {
		_countLabel->setText(QStringLiteral("0"));
		_historyView->setUpdatesEnabled(true);
		_reloadingHistory = false;
		return;
	}

	const ChatKey curKey{ _currentPeer, 0 };
	const auto msgs = _backend->messages(curKey);
	MessageKey newOldestId = 0;
	for (const auto &m : msgs) {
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
	if (_backend->isLoadingOlderMessages(curKey)) {
		fullHtml += QStringLiteral(
			"<div style='text-align:center; color:#4A6E94; font-size:7.5pt; padding:3px 0; border-bottom:1px solid #D8E6F4;'>"
			"Загрузка более ранних сообщений...</div>");
	}

	const bool onlyDel = _cbOnlyDeleted->isChecked();
	int shown = 0;
	for (const auto &msg : msgs) {
		if (onlyDel && !msg.isDeleted) continue;
		++shown;
		_renderedMessages.insert(msg.id, msg);
		fullHtml += MessageRenderer::renderMessageHtml(
			_historyView->document(),
			msg,
			true,
			false,
			_smilies,
			_renderUnicodeAsKolobok);
	}
	_historyView->setHtml(fullHtml);
	if (auto *doc = _historyView->document()) {
		doc->setTextWidth(_historyView->viewport()->width());
		if (auto *layout = doc->documentLayout()) {
			(void)layout->documentSize();
		}
	}
	_countLabel->setText(QString::number(shown));

	if (sb) {
		if (prependedOlder) {
			sb->setValue(qMax(0, sb->maximum() - distFromBottom));
		} else if (wasAtBottom) {
			sb->setValue(sb->maximum());
		} else {
			sb->setValue(qMin(prevVal, sb->maximum()));
		}
	}
	_historyView->setUpdatesEnabled(true);
	_reloadingHistory = false;
	repositionScrollDownButton();
	updateScrollDownButtonVisibility();
}

void MessageHistoryDialog::findNext() {
	const QString needle = _searchEdit->text();
	if (needle.isEmpty()) {
		_searchStatus->setText(QStringLiteral("Введите текст для поиска"));
		return;
	}
	QTextDocument::FindFlags flags;
	if (_cbCaseSensitive->isChecked()) flags |= QTextDocument::FindCaseSensitively;
	if (_cbWholeWord->isChecked()) flags |= QTextDocument::FindWholeWords;
	if (_rbUp->isChecked()) flags |= QTextDocument::FindBackward;

	const bool found = _historyView->find(needle, flags);
	_searchStatus->setText(found ? QStringLiteral("Найдено") : QStringLiteral("Больше совпадений нет"));
}

void MessageHistoryDialog::saveHistoryToFile() {
	if (!_backend || _currentPeer == 0) return;
	const auto info = _backend->contact(_currentPeer);
	QString safeName = info.displayName;
	safeName.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|]")), QStringLiteral("_"));
	const QString path = QFileDialog::getSaveFileName(
		this,
		QStringLiteral("Сохранить историю сообщений"),
		QStringLiteral("%1_history.txt").arg(safeName.isEmpty() ? QStringLiteral("history") : safeName),
		QStringLiteral("Text files (*.txt);;All files (*.*)"));
	if (path.isEmpty()) return;

	QFile f(path);
	if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
		return;
	}
	QTextStream out(&f);
	for (const auto &m : _backend->messages(ChatKey{ _currentPeer, 0 })) {
		if (_cbOnlyDeleted->isChecked() && !m.isDeleted) continue;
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

void MessageHistoryDialog::repositionScrollDownButton() {
	if (!_scrollDownBtn || !_historyView) return;
	const QSize vp = _historyView->viewport()->size();
	const int x = qMax(4, vp.width() - _scrollDownBtn->width() - 8);
	const int y = qMax(4, vp.height() - _scrollDownBtn->height() - 8);
	_scrollDownBtn->move(x, y);
	_scrollDownBtn->raise();
}

void MessageHistoryDialog::updateScrollDownButtonVisibility() {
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

void MessageHistoryDialog::scrollToBottom() {
	if (!_historyView) return;
	if (auto *sb = _historyView->verticalScrollBar()) {
		sb->setValue(sb->maximum());
	}
	updateScrollDownButtonVisibility();
}

bool MessageHistoryDialog::eventFilter(QObject *watched, QEvent *event) {
	if (_historyView && watched == _historyView->viewport() && event->type() == QEvent::Resize) {
		repositionScrollDownButton();
	}
	return QDialog::eventFilter(watched, event);
}

MessageKey MessageHistoryDialog::messageIdAtDocPosition(int docPos) const {
	if (!_historyView) return 0;
	auto *doc = _historyView->document();
	if (!doc) return 0;
	QTextBlock block = doc->findBlock(qBound(0, docPos, qMax(0, doc->characterCount() - 1)));
	while (block.isValid()) {
		for (auto it = block.begin(); !it.atEnd(); ++it) {
			const QTextFragment frag = it.fragment();
			if (!frag.isValid()) continue;
			for (const QString &name : frag.charFormat().anchorNames()) {
				if (name.startsWith(QStringLiteral("msg_"))) {
					bool ok = false;
					const MessageKey id = name.mid(4).toLongLong(&ok);
					if (ok && id != 0) return id;
				}
			}
		}
		block = block.previous();
	}
	return 0;
}

void MessageHistoryDialog::showHistoryContextMenu(const QPoint &pos) {
	if (!_historyView) return;
	const QTextCursor cur = _historyView->textCursor();
	const bool hasSel = cur.hasSelection() && !cur.selectedText().trimmed().isEmpty();
	const QString anchorHref = _historyView->anchorAt(pos);
	MessageKey clickMsgId = 0;
	if (anchorHref.startsWith(QStringLiteral("gram2k://media/"))
		|| anchorHref.startsWith(QStringLiteral("gram2k://voice/"))) {
		bool ok = false;
		const MessageKey parsed = QUrl(anchorHref).path().mid(1).toLongLong(&ok);
		if (ok && parsed != 0) clickMsgId = parsed;
	}
	if (clickMsgId == 0) {
		clickMsgId = messageIdAtDocPosition(_historyView->cursorForPosition(pos).position());
	}
	const ChatKey curKey{ _currentPeer, 0 };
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

	if (hasMedia && _backend && _currentPeer != 0) {
		actMediaOpen = (msgIt->attachmentKind == AttachmentKind::Voice)
			? menu.addAction(Theme::icon(Theme::IconId::SoundToggle), msgIt->isVoicePlaying ? QStringLiteral("Пауза") : QStringLiteral("Воспроизвести"))
			: menu.addAction(Theme::icon(Theme::IconId::UserInfo), QStringLiteral("Открыть"));
		actMediaSaveAs = menu.addAction(Theme::icon(Theme::IconId::SaveChat), QStringLiteral("Сохранить как..."));
		actMediaShowFolder = menu.addAction(Theme::icon(Theme::IconId::GroupsToggle), QStringLiteral("Показать на диске"));
		actMediaShowFolder->setEnabled(!_backend->mediaLocalFilePath(curKey, clickMsgId).isEmpty());
		menu.addSeparator();
	} else if (isHttpLink) {
		actOpenUrl = menu.addAction(Theme::icon(Theme::IconId::Search), QStringLiteral("Открыть в браузере"));
		actCopyUrl = menu.addAction(Theme::icon(Theme::IconId::Quote), QStringLiteral("Копировать ссылку"));
		menu.addSeparator();
	}

	QAction *actCopy = menu.addAction(QStringLiteral("Копировать"));
	actCopy->setEnabled(hasSel);
	QAction *actSelectAll = menu.addAction(QStringLiteral("Выделить всё"));

	QAction *chosen = menu.exec(_historyView->viewport()->mapToGlobal(pos));
	if (!chosen) return;

	if (chosen == actCopyCode && !copySnippet.isEmpty()) {
		if (auto *cb = QApplication::clipboard()) cb->setText(copySnippet);
		if (_searchStatus) _searchStatus->setText(QStringLiteral("✓ Скопировано в буфер обмена"));
	} else if (chosen == actMediaOpen && _backend) {
		if (msgIt->attachmentKind == AttachmentKind::Voice) {
			_backend->toggleVoicePlayback(curKey, clickMsgId);
		} else {
			_backend->openMedia(curKey, clickMsgId);
		}
	} else if (chosen == actMediaSaveAs && _backend) {
		const QString suggested = _backend->suggestedMediaFileName(curKey, clickMsgId);
		const QString baseDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
		const QString dest = QFileDialog::getSaveFileName(
			this, QStringLiteral("Сохранить как"), QDir(baseDir).filePath(suggested));
		if (!dest.isEmpty()) {
			_backend->saveMediaToFile(curKey, clickMsgId, dest);
		}
	} else if (chosen == actMediaShowFolder && _backend) {
		_backend->showMediaInFolder(curKey, clickMsgId);
	} else if (chosen == actOpenUrl) {
		QDesktopServices::openUrl(QUrl::fromUserInput(anchorHref));
	} else if (chosen == actCopyUrl) {
		if (auto *cb = QApplication::clipboard()) cb->setText(anchorHref);
	} else if (chosen == actCopy) {
		_historyView->copy();
	} else if (chosen == actSelectAll) {
		_historyView->selectAll();
	}
}

} // namespace Gram2k
