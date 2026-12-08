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
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtGui/QAbstractTextDocumentLayout>
#include <QtGui/QClipboard>
#include <QtGui/QDesktopServices>
#include <QtGui/QKeySequence>
#include <QtGui/QShortcut>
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
constexpr int kHistoryPageLimit = 50;
constexpr int kSearchPageLimit = 50;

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
		connect(_backend, &IShellBackend::historySliceLoaded, this,
			[this](int reqId, PeerKey peerId, const QVector<MessageItem> &msgs, bool hasMore) {
				if (reqId != _activeHistoryReqId || peerId != _currentPeer) {
					return;
				}
				const bool wasInitial = _messages.isEmpty();
				_loadingHistory = false;
				_hasMoreOlder = hasMore;
				setLoadingIndicatorVisible(false);

				for (const auto &m : msgs) {
					_messages.insert(m.id, m);
				}
				renderCurrentMessages(wasInitial);
			});

		connect(_backend, &IShellBackend::historyAroundLoaded, this,
			[this](int reqId, PeerKey peerId, MessageKey targetMsgId, const QVector<MessageItem> &msgs, bool hasOlder, bool) {
				if (reqId != _activeAroundReqId || peerId != _currentPeer) {
					return;
				}
				_loadingHistory = false;
				_hasMoreOlder = hasOlder;
				setLoadingIndicatorVisible(false);

				if (!msgs.isEmpty()) {
					_messages.clear();
					_lastOldestMsgId = 0;
					for (const auto &m : msgs) {
						_messages.insert(m.id, m);
					}
				}
				_highlightedMsgId = targetMsgId;
				renderCurrentMessages(false, targetMsgId);
			});

		connect(_backend, &IShellBackend::peerSearchResultsReady, this,
			[this](int reqId, PeerKey peerId, const QString &query, int totalCount, const QVector<MessageItem> &matches, bool hasMore) {
				if (reqId != _activeSearchReqId || peerId != _currentPeer || query != _activeSearchQuery) {
					return;
				}
				_searchInFlight = false;
				_searchHasMore = hasMore;
				if (totalCount > _searchServerTotal) {
					_searchServerTotal = totalCount;
				}
				if (!matches.isEmpty()) {
					_searchLastServerOffset = matches.last().id;
				}

				const int prevCount = _searchMatches.size();
				for (const auto &m : matches) {
					if (!matchesClientFilter(m, _activeSearchQuery)) {
						continue;
					}
					bool dup = false;
					for (const auto &existing : _searchMatches) {
						if (existing.id == m.id) {
							dup = true;
							break;
						}
					}
					if (!dup) {
						_searchMatches.append(m);
					}
				}

				// If client-side filters (case/whole-word/deleted) excluded every item on this page,
				// transparently keep paging through server results (bounded to avoid runaway requests).
				if (_searchMatches.size() == prevCount && _searchHasMore && _searchEmptyPageRetries < 6) {
					++_searchEmptyPageRetries;
					requestNextSearchPage();
					return;
				}
				_searchEmptyPageRetries = 0;

				if (_searchMatches.isEmpty()) {
					_searchStatus->setText(QStringLiteral("Совпадений не найдено"));
					_highlightedMsgId = 0;
					_searchAdvanceAfterPage = false;
					return;
				}

				if (_currentMatchIndex < 0) {
					navigateToMatch(0);
				} else if (_searchAdvanceAfterPage && _currentMatchIndex + 1 < _searchMatches.size()) {
					_searchAdvanceAfterPage = false;
					navigateToMatch(_currentMatchIndex + 1);
				} else {
					_searchAdvanceAfterPage = false;
					const int shownTotal = (_activeSearchCaseSensitive || _activeSearchWholeWord || _activeSearchOnlyDeleted)
						? _searchMatches.size()
						: qMax(_searchServerTotal, static_cast<int>(_searchMatches.size()));
					_searchStatus->setText(QStringLiteral("Найдено: %1 / %2 (конец списка)")
						.arg(_currentMatchIndex + 1)
						.arg(shownTotal));
				}
			});

		connect(_backend, &IShellBackend::messageThumbnailReady, this,
			[this](PeerKey peerId, MessageKey msgId, const QImage &thumb) {
				if (peerId != _currentPeer || !_historyView || thumb.isNull()) return;
				if (auto mIt = _messages.find(msgId); mIt != _messages.end()) {
					mIt->thumbnail = thumb;
				}
				const auto rIt = _renderedMessages.find(msgId);
				if (rIt == _renderedMessages.end()) return;
				rIt->thumbnail = thumb;
				if (auto *doc = _historyView->document()) {
					const QString thumbUri = QStringLiteral("gram2k-thumb://%1").arg(msgId);
					doc->addResource(QTextDocument::ImageResource, QUrl(thumbUri), thumb);
				}
				_historyView->viewport()->update();
			});

		connect(_backend, &IShellBackend::voicePlaybackStateChanged, this,
			[this](PeerKey peerId, MessageKey msgId, bool playing, const QString &progressText) {
				if (peerId != _currentPeer || !_historyView) return;
				if (auto mIt = _messages.find(msgId); mIt != _messages.end()) {
					mIt->isVoicePlaying = playing;
					mIt->voiceProgressText = progressText;
				}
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
	setWindowIcon(Theme::appWindowIcon());
	resize(680, 540);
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

	auto *findShortcut = new QShortcut(QKeySequence::Find, this);
	connect(findShortcut, &QShortcut::activated, this, &MessageHistoryDialog::focusSearchInput);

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
	connect(_cbOnlyDeleted, &QCheckBox::toggled, this, [this] {
		resetSearchState();
		renderCurrentMessages(true);
	});
	leftCol->addWidget(_cbOnlyDeleted);

	_contactList = new QListWidget(this);
	_contactList->setFixedWidth(190);
	_contactList->setIconSize(QSize(16, 16));
	_contactList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	_contactList->setTextElideMode(Qt::ElideRight);
	connect(_contactList, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *cur, QListWidgetItem *) {
		if (!cur) return;
		const PeerKey nextPeer = static_cast<PeerKey>(cur->data(kHistoryPeerRole).toULongLong());
		_currentPeer = nextPeer;
		loadInitialHistory();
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
	_rbUp->setChecked(true); // Telegram default: walk upwards into older history matches
	dirCol->addWidget(_rbUp);
	dirCol->addWidget(_rbDown);
	dirCol->addStretch(1);
	searchLay->addLayout(dirCol);

	auto *inpCol = new QVBoxLayout();
	inpCol->setSpacing(4);
	auto *inpRow = new QHBoxLayout();
	inpRow->setSpacing(4);
	_searchEdit = new QLineEdit(gbSearch);
	_searchEdit->setPlaceholderText(QStringLiteral("Поиск по всей истории чата..."));
	connect(_searchEdit, &QLineEdit::returnPressed, this, &MessageHistoryDialog::findNext);
	inpRow->addWidget(_searchEdit, 1);

	auto *btnFind = new QipActionButton(QStringLiteral("Найти далее"), gbSearch);
	btnFind->setFixedWidth(96);
	btnFind->setIcon(Theme::icon(Theme::IconId::Search));
	connect(btnFind, &QPushButton::clicked, this, &MessageHistoryDialog::findNext);
	inpRow->addWidget(btnFind);
	inpCol->addLayout(inpRow);

	_searchStatus = new QLabel(QStringLiteral("Поиск по всей истории (Enter)"), gbSearch);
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

	_loadingLabel = new QLabel(QStringLiteral("Загрузка истории..."), _historyView->viewport());
	_loadingLabel->setStyleSheet(QStringLiteral(
		"QLabel { background: #E4F0FC; border: 1px solid #9CB8D8; color: #204A7A; "
		"font-family: Tahoma; font-size: 7.5pt; padding: 2px 8px; }"));
	_loadingLabel->adjustSize();
	_loadingLabel->hide();

	_scrollDownBtn = new QipScrollDownButton(_historyView->viewport());
	_scrollDownBtn->hide();
	connect(_scrollDownBtn, &QToolButton::clicked, this, &MessageHistoryDialog::scrollToBottom);

	if (auto *sb = _historyView->verticalScrollBar()) {
		connect(sb, &QScrollBar::valueChanged, this, [this](int value) {
			updateScrollDownButtonVisibility();
			if (_reloadingHistory) return;
			_userScrolledDuringRestore = true;
			if (!_backend || _currentPeer == 0) return;
			auto *bar = _historyView->verticalScrollBar();
			if (bar && bar->maximum() > 0 && value <= 36 && _hasMoreOlder && !_loadingHistory) {
				loadOlderHistorySlice();
			}
		});
		connect(sb, &QScrollBar::rangeChanged, this, [this](int, int) {
			updateScrollDownButtonVisibility();
		});
	}

	rightCol->addWidget(_historyView, 1);

	// Bottom bar
	auto *bot = new QHBoxLayout();
	bot->setSpacing(6);

	auto *btnRefresh = new QipActionButton(QStringLiteral("Обновить"), this);
	btnRefresh->setFixedWidth(100);
	btnRefresh->setIcon(Theme::icon(Theme::IconId::OnlineFilter));
	connect(btnRefresh, &QPushButton::clicked, this, &MessageHistoryDialog::loadInitialHistory);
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
	if (peerId == 0) return;
	for (int i = 0; i < _contactList->count(); ++i) {
		if (static_cast<PeerKey>(_contactList->item(i)->data(kHistoryPeerRole).toULongLong()) == peerId) {
			if (_contactList->currentRow() == i) {
				if (_messages.isEmpty()) {
					loadInitialHistory();
				}
			} else {
				_contactList->setCurrentRow(i);
			}
			return;
		}
	}
	// Contact might be filtered out by _contactFilter: clear filter and retry
	if (!_contactFilter->text().isEmpty()) {
		_contactFilter->clear();
		for (int i = 0; i < _contactList->count(); ++i) {
			if (static_cast<PeerKey>(_contactList->item(i)->data(kHistoryPeerRole).toULongLong()) == peerId) {
				_contactList->setCurrentRow(i);
				return;
			}
		}
	}
}

void MessageHistoryDialog::focusSearchInput() {
	if (_searchEdit) {
		_searchEdit->setFocus();
		_searchEdit->selectAll();
	}
}

void MessageHistoryDialog::resetSearchState() {
	_activeSearchQuery.clear();
	_activeSearchReqId = 0;
	_searchServerTotal = 0;
	_searchHasMore = false;
	_searchInFlight = false;
	_searchAdvanceAfterPage = false;
	_searchEmptyPageRetries = 0;
	_searchLastServerOffset = 0;
	_searchMatches.clear();
	_currentMatchIndex = -1;
	_highlightedMsgId = 0;
}

void MessageHistoryDialog::loadInitialHistory() {
	resetSearchState();
	_messages.clear();
	_renderedMessages.clear();
	_lastOldestMsgId = 0;
	_hasMoreOlder = true;
	_loadingHistory = false;
	_activeHistoryReqId = 0;
	_activeAroundReqId = 0;

	if (_historyView) {
		_historyView->clear();
	}
	if (_countLabel) {
		_countLabel->setText(QStringLiteral("0"));
	}
	if (_searchStatus) {
		_searchStatus->setText(QStringLiteral("Поиск по всей истории (Enter)"));
	}
	if (!_backend || _currentPeer == 0) {
		setLoadingIndicatorVisible(false);
		return;
	}

	_loadingHistory = true;
	setLoadingIndicatorVisible(true, QStringLiteral("Загрузка истории..."));
	_activeHistoryReqId = _backend->requestHistorySlice(_currentPeer, 0, kHistoryPageLimit);
}

void MessageHistoryDialog::loadOlderHistorySlice() {
	if (!_backend || _currentPeer == 0 || _loadingHistory || !_hasMoreOlder || _messages.isEmpty()) {
		return;
	}
	const MessageKey oldestId = _messages.firstKey();
	if (oldestId <= 1) {
		_hasMoreOlder = false;
		return;
	}
	_loadingHistory = true;
	setLoadingIndicatorVisible(true, QStringLiteral("Загрузка более ранних сообщений..."));
	_activeHistoryReqId = _backend->requestHistorySlice(_currentPeer, oldestId, kHistoryPageLimit);
}

bool MessageHistoryDialog::findMessageBlockTopY(MessageKey msgId, qreal *topYOut) const {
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

bool MessageHistoryDialog::findTopVisibleMessageAnchor(MessageKey *msgIdOut, qreal *viewportOffsetOut) const {
	if (!_historyView) return false;
	auto *sb = _historyView->verticalScrollBar();
	const qreal scrollY = sb ? sb->value() : 0.0;
	const QTextCursor topCur = _historyView->cursorForPosition(QPoint(6, 6));
	MessageKey anchorId = messageIdAtDocPosition(topCur.position());
	if (anchorId == 0 && !_messages.isEmpty()) {
		anchorId = _messages.firstKey();
	}
	qreal blockTop = 0.0;
	if (anchorId != 0 && findMessageBlockTopY(anchorId, &blockTop)) {
		if (msgIdOut) *msgIdOut = anchorId;
		if (viewportOffsetOut) *viewportOffsetOut = blockTop - scrollY;
		return true;
	}
	return false;
}

void MessageHistoryDialog::renderCurrentMessages(bool scrollToBottomAfter, MessageKey jumpToMsgId) {
	auto *sb = _historyView->verticalScrollBar();
	const bool wasEmpty = _historyView->document()->isEmpty() || _renderedMessages.isEmpty();
	const int prevVal = sb ? sb->value() : 0;
	const int prevMax = sb ? sb->maximum() : 0;
	const int distFromBottom = qMax(0, prevMax - prevVal);

	MessageKey anchorMsgId = 0;
	qreal anchorViewportOffset = 0.0;
	const bool hasAnchor = !wasEmpty && !scrollToBottomAfter && jumpToMsgId == 0
		&& findTopVisibleMessageAnchor(&anchorMsgId, &anchorViewportOffset);

	_reloadingHistory = true;
	_userScrolledDuringRestore = false;
	_historyView->setUpdatesEnabled(false);
	_historyView->clear();
	_renderedMessages.clear();

	const MessageKey newOldestId = _messages.isEmpty() ? 0 : _messages.firstKey();
	const bool prependedOlder = (!wasEmpty && _lastOldestMsgId != 0 && newOldestId != 0 && newOldestId < _lastOldestMsgId);
	if (newOldestId != 0) {
		_lastOldestMsgId = newOldestId;
	}

	QString fullHtml;
	fullHtml.reserve(_messages.size() * 512);
	const bool onlyDel = _cbOnlyDeleted->isChecked();
	int shown = 0;
	for (auto it = _messages.constBegin(); it != _messages.constEnd(); ++it) {
		const auto &msg = it.value();
		if (onlyDel && !msg.isDeleted) continue;
		++shown;
		_renderedMessages.insert(msg.id, msg);
		const bool isHighlighted = (_highlightedMsgId != 0 && msg.id == _highlightedMsgId);
		fullHtml += MessageRenderer::renderMessageHtml(
			_historyView->document(),
			msg,
			true,
			isHighlighted,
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

	if (jumpToMsgId != 0 && _renderedMessages.contains(jumpToMsgId)) {
		const QString anchor = QStringLiteral("msg_%1").arg(jumpToMsgId);
		_historyView->scrollToAnchor(anchor);
		// Center the matched message slightly down from the very top edge so context above is visible
		if (sb) {
			sb->setValue(qMax(0, sb->value() - 60));
		}
	} else if (sb) {
		if (prependedOlder) {
			restoreAnchorPosition();
			QTimer::singleShot(0, this, [this, restoreAnchorPosition]() {
				if (_userScrolledDuringRestore || _reloadingHistory) return;
				_reloadingHistory = true;
				restoreAnchorPosition();
				_reloadingHistory = false;
				updateScrollDownButtonVisibility();
			});
		} else if (scrollToBottomAfter || wasEmpty) {
			sb->setValue(sb->maximum());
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

bool MessageHistoryDialog::matchesClientFilter(const MessageItem &m, const QString &needle) const {
	if (_activeSearchOnlyDeleted && !m.isDeleted) {
		return false;
	}
	if (!_activeSearchCaseSensitive && !_activeSearchWholeWord) {
		return true;
	}
	const QString hay = m.text + QLatin1Char('\n') + m.attachmentTitle;
	if (_activeSearchWholeWord) {
		const QString escaped = QRegularExpression::escape(needle);
		QRegularExpression re(
			QStringLiteral("(?<!\\w)%1(?!\\w)").arg(escaped),
			_activeSearchCaseSensitive
				? QRegularExpression::UseUnicodePropertiesOption
				: (QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption));
		return re.match(hay).hasMatch();
	}
	return hay.contains(needle, _activeSearchCaseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive);
}

void MessageHistoryDialog::startServerSearch(const QString &query) {
	resetSearchState();
	_activeSearchQuery = query;
	_activeSearchCaseSensitive = _cbCaseSensitive->isChecked();
	_activeSearchWholeWord = _cbWholeWord->isChecked();
	_activeSearchOnlyDeleted = _cbOnlyDeleted->isChecked();

	if (!_backend || _currentPeer == 0) {
		_searchStatus->setText(QStringLiteral("Выберите контакт"));
		return;
	}
	_searchInFlight = true;
	_searchStatus->setText(QStringLiteral("Поиск по всей истории..."));
	_activeSearchReqId = _backend->requestPeerSearch(_currentPeer, _activeSearchQuery, 0, kSearchPageLimit);
}

void MessageHistoryDialog::requestNextSearchPage() {
	if (!_backend || _currentPeer == 0 || _activeSearchQuery.isEmpty() || _searchInFlight || !_searchHasMore) {
		return;
	}
	_searchInFlight = true;
	_searchStatus->setText(QStringLiteral("Подгрузка следующих совпадений..."));
	_activeSearchReqId = _backend->requestPeerSearch(
		_currentPeer,
		_activeSearchQuery,
		_searchLastServerOffset,
		kSearchPageLimit);
}

void MessageHistoryDialog::navigateToMatch(int index) {
	if (index < 0 || index >= _searchMatches.size()) {
		return;
	}
	_currentMatchIndex = index;
	const MessageItem &match = _searchMatches.at(index);
	const bool filtered = _activeSearchCaseSensitive || _activeSearchWholeWord || _activeSearchOnlyDeleted;
	const int shownTotal = filtered
		? _searchMatches.size()
		: qMax(_searchServerTotal, static_cast<int>(_searchMatches.size()));
	_searchStatus->setText(QStringLiteral("Найдено: %1 / %2  (%3)")
		.arg(index + 1)
		.arg(shownTotal)
		.arg(match.timestamp.toString(QStringLiteral("d/MM/yyyy HH:mm"))));

	_highlightedMsgId = match.id;
	if (_renderedMessages.contains(match.id)) {
		renderCurrentMessages(false, match.id);
	} else if (_backend) {
		_loadingHistory = true;
		setLoadingIndicatorVisible(true, QStringLiteral("Переход к найденному сообщению..."));
		_activeAroundReqId = _backend->requestHistoryAround(_currentPeer, match.id, 40);
	}
}

void MessageHistoryDialog::findNext() {
	const QString needle = _searchEdit->text().trimmed();
	if (needle.isEmpty()) {
		_searchStatus->setText(QStringLiteral("Введите текст для поиска"));
		return;
	}
	const bool sameQuery = (needle == _activeSearchQuery)
		&& (_cbCaseSensitive->isChecked() == _activeSearchCaseSensitive)
		&& (_cbWholeWord->isChecked() == _activeSearchWholeWord)
		&& (_cbOnlyDeleted->isChecked() == _activeSearchOnlyDeleted);

	if (!sameQuery) {
		startServerSearch(needle);
		return;
	}
	if (_searchInFlight) {
		return;
	}
	if (_searchMatches.isEmpty()) {
		_searchStatus->setText(QStringLiteral("Совпадений не найдено"));
		return;
	}

	if (_rbUp->isChecked()) {
		// Up = older match (matches are ordered newest -> oldest)
		const int nextIdx = _currentMatchIndex + 1;
		if (nextIdx < _searchMatches.size()) {
			navigateToMatch(nextIdx);
		} else if (_searchHasMore) {
			_searchAdvanceAfterPage = true;
			requestNextSearchPage();
		} else {
			_searchStatus->setText(QStringLiteral("Достигнуто самое раннее совпадение (%1 / %2)")
				.arg(_currentMatchIndex + 1)
				.arg(_searchMatches.size()));
		}
	} else {
		// Down = newer match
		const int prevIdx = _currentMatchIndex - 1;
		if (prevIdx >= 0) {
			navigateToMatch(prevIdx);
		} else {
			_searchStatus->setText(QStringLiteral("Достигнуто самое новое совпадение (1 / %1)")
				.arg(qMax(_searchServerTotal, static_cast<int>(_searchMatches.size()))));
		}
	}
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
	for (auto it = _messages.constBegin(); it != _messages.constEnd(); ++it) {
		const auto &m = it.value();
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

void MessageHistoryDialog::setLoadingIndicatorVisible(bool visible, const QString &text) {
	if (!_loadingLabel || !_historyView) return;
	if (visible) {
		if (!text.isEmpty()) {
			_loadingLabel->setText(text);
		}
		_loadingLabel->adjustSize();
		const QSize vp = _historyView->viewport()->size();
		const int x = qMax(6, (vp.width() - _loadingLabel->width()) / 2);
		_loadingLabel->move(x, 6);
		_loadingLabel->show();
		_loadingLabel->raise();
	} else {
		_loadingLabel->hide();
	}
}

void MessageHistoryDialog::repositionScrollDownButton() {
	if (_scrollDownBtn && _historyView) {
		const QSize vp = _historyView->viewport()->size();
		const int x = qMax(4, vp.width() - _scrollDownBtn->width() - 8);
		const int y = qMax(4, vp.height() - _scrollDownBtn->height() - 8);
		_scrollDownBtn->move(x, y);
		_scrollDownBtn->raise();
	}
	if (_loadingLabel && _loadingLabel->isVisible() && _historyView) {
		const QSize vp = _historyView->viewport()->size();
		const int x = qMax(6, (vp.width() - _loadingLabel->width()) / 2);
		_loadingLabel->move(x, 6);
		_loadingLabel->raise();
	}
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
	QTextBlock block = doc->findBlock(qMax(0, docPos));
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
	QAction *actJumpChat = nullptr;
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

	if (clickMsgId != 0 && _currentPeer != 0) {
		actJumpChat = menu.addAction(Theme::icon(Theme::IconId::SendBtn), QStringLiteral("Перейти к сообщению в чате"));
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
	} else if (chosen == actJumpChat && clickMsgId != 0 && _currentPeer != 0) {
		Q_EMIT jumpToChatMessageRequested(_currentPeer, clickMsgId);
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
