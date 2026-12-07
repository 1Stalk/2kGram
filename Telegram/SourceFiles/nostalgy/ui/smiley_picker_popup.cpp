#include "nostalgy/ui/smiley_picker_popup.h"

#include "nostalgy/packs/smiley_manager.h"
#include "nostalgy/ui/theme.h"
#include "nostalgy/ui/widgets.h"

#include <QtCore/QSet>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtWidgets/QApplication>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QVBoxLayout>

namespace Nostalgy {
namespace {

struct EmojiCat {
	const char *name;
	QStringList items;
};

const QVector<EmojiCat> &telegramEmojiCategories() {
	static const QVector<EmojiCat> cats = {
		{ "Смайлы", {
			QStringLiteral("😀"), QStringLiteral("😃"), QStringLiteral("😄"), QStringLiteral("😁"),
			QStringLiteral("😅"), QStringLiteral("😂"), QStringLiteral("🤣"), QStringLiteral("😊"),
			QStringLiteral("😇"), QStringLiteral("🙂"), QStringLiteral("😉"), QStringLiteral("😍"),
			QStringLiteral("🥰"), QStringLiteral("😘"), QStringLiteral("😜"), QStringLiteral("🤪"),
			QStringLiteral("😎"), QStringLiteral("🤓"), QStringLiteral("🧐"), QStringLiteral("🤔"),
			QStringLiteral("🤨"), QStringLiteral("😐"), QStringLiteral("😑"), QStringLiteral("🙄"),
			QStringLiteral("😳"), QStringLiteral("🥺"), QStringLiteral("😢"), QStringLiteral("😭"),
			QStringLiteral("😡"), QStringLiteral("🤬"), QStringLiteral("🤯"), QStringLiteral("😱"),
		} },
		{ "Жесты", {
			QStringLiteral("👍"), QStringLiteral("👎"), QStringLiteral("👌"), QStringLiteral("✌️"),
			QStringLiteral("🤞"), QStringLiteral("🤟"), QStringLiteral("🤘"), QStringLiteral("👏"),
			QStringLiteral("🙌"), QStringLiteral("🙏"), QStringLiteral("🤝"), QStringLiteral("💪"),
			QStringLiteral("👋"), QStringLiteral("🤚"), QStringLiteral("🤦"), QStringLiteral("🤷"),
			QStringLiteral("✍️"), QStringLiteral("👀"), QStringLiteral("💀"), QStringLiteral("🤡"),
		} },
		{ "Эффекты", {
			QStringLiteral("❤️"), QStringLiteral("🧡"), QStringLiteral("💛"), QStringLiteral("💚"),
			QStringLiteral("💙"), QStringLiteral("💜"), QStringLiteral("💔"), QStringLiteral("🔥"),
			QStringLiteral("✨"), QStringLiteral("⭐"), QStringLiteral("🌟"), QStringLiteral("🎉"),
			QStringLiteral("🎊"), QStringLiteral("🏆"), QStringLiteral("🚀"), QStringLiteral("💎"),
			QStringLiteral("☕"), QStringLiteral("🍻"), QStringLiteral("🌹"), QStringLiteral("🎵"),
		} },
	};
	return cats;
}

} // namespace

// --- KolobokGridWidget ---

KolobokGridWidget::KolobokGridWidget(SmileyManager *smilies, QWidget *parent)
: QWidget(parent)
, _smilies(smilies) {
	setMouseTracking(true);
	setFocusPolicy(Qt::NoFocus);
	setAttribute(Qt::WA_OpaquePaintEvent, true);
	if (_smilies) {
		connect(_smilies, &SmileyManager::frameTick, this, [this](const QSet<QString> &) {
			if (isVisible()) {
				update();
			}
		});
		connect(_smilies, &SmileyManager::packReloaded, this, [this] {
			updateGeometry();
			update();
		});
	}
}

KolobokGridWidget::~KolobokGridWidget() {
	updateAnimatorAttachment(false);
}

void KolobokGridWidget::updateAnimatorAttachment(bool active) {
	if (!_smilies || _animatorAcquired == active) return;
	_animatorAcquired = active;
	if (active) {
		_smilies->acquireAnimator();
	} else {
		_smilies->releaseAnimator();
	}
}

void KolobokGridWidget::showEvent(QShowEvent *event) {
	QWidget::showEvent(event);
	updateAnimatorAttachment(true);
}

void KolobokGridWidget::hideEvent(QHideEvent *event) {
	QWidget::hideEvent(event);
	updateAnimatorAttachment(false);
}

QSize KolobokGridWidget::sizeHint() const {
	const int total = _smilies ? _smilies->entries().size() : 0;
	const int rows = qMax(1, (total + _cols - 1) / _cols);
	return QSize(_cols * _cellW + 8, rows * _cellH + 8);
}

int KolobokGridWidget::indexAt(const QPoint &pos) const {
	if (!_smilies) return -1;
	const int x = pos.x() - 4;
	const int y = pos.y() - 4;
	if (x < 0 || y < 0) return -1;
	const int col = x / _cellW;
	const int row = y / _cellH;
	if (col < 0 || col >= _cols) return -1;
	const int idx = row * _cols + col;
	return (idx >= 0 && idx < _smilies->entries().size()) ? idx : -1;
}

void KolobokGridWidget::paintEvent(QPaintEvent *) {
	QPainter p(this);
	p.fillRect(rect(), Qt::white);
	if (!_smilies || _smilies->entries().isEmpty()) {
		return;
	}
	const auto &entries = _smilies->entries();
	for (int i = 0; i < entries.size(); ++i) {
		const int row = i / _cols;
		const int col = i % _cols;
		const QRect cell(4 + col * _cellW, 4 + row * _cellH, _cellW, _cellH);

		if (i == _hoverIdx) {
			p.fillRect(cell.adjusted(1, 1, -1, -1), QColor(0xDA, 0xEC, 0xFF));
			p.setPen(QColor(0x35, 0x7E, 0xC9));
			p.drawRect(cell.adjusted(1, 1, -2, -2));
		}

		const auto &e = entries[i];
		if (!e.frames.isEmpty()) {
			const int fIdx = qBound(0, e.currentFrame, e.frames.size() - 1);
			const QImage &frame = e.frames[fIdx].image;
			if (!frame.isNull()) {
				const QSize drawSz = frame.size().boundedTo(QSize(_cellW - 6, _cellH - 6));
				const int dx = cell.x() + (cell.width() - drawSz.width()) / 2;
				const int dy = cell.y() + (cell.height() - drawSz.height()) / 2;
				p.drawImage(QRect(dx, dy, drawSz.width(), drawSz.height()), frame);
			}
		}
	}
}

void KolobokGridWidget::mouseMoveEvent(QMouseEvent *event) {
	const int idx = indexAt(event->pos());
	if (idx != _hoverIdx) {
		_hoverIdx = idx;
		if (_smilies && idx >= 0 && idx < _smilies->entries().size()) {
			const auto &e = _smilies->entries()[idx];
			Q_EMIT hoveredSmileyChanged(e.title, e.primaryCode);
			setToolTip(QStringLiteral("%1 (%2)").arg(e.title, e.primaryCode));
		} else {
			Q_EMIT hoveredSmileyChanged(QString(), QString());
			setToolTip(QString());
		}
		update();
	}
}

void KolobokGridWidget::mouseReleaseEvent(QMouseEvent *event) {
	if (event->button() != Qt::LeftButton || !_smilies) return;
	const int idx = indexAt(event->pos());
	if (idx >= 0 && idx < _smilies->entries().size()) {
		const bool keepOpen = (event->modifiers() & Qt::ShiftModifier);
		Q_EMIT smileyActivated(_smilies->entries()[idx].primaryCode, keepOpen);
	}
}

void KolobokGridWidget::leaveEvent(QEvent *) {
	if (_hoverIdx != -1) {
		_hoverIdx = -1;
		Q_EMIT hoveredSmileyChanged(QString(), QString());
		update();
	}
}

// --- SmileyPickerPopup ---

SmileyPickerPopup::SmileyPickerPopup(SmileyManager *smilies, QWidget *parent)
: QFrame(parent, Qt::Popup)
, _smilies(smilies) {
	setupUi();
}

void SmileyPickerPopup::setupUi() {
	setObjectName(QStringLiteral("QipSmileyPopup"));
	setFrameShape(QFrame::Box);
	setFixedSize(314, 282);
	setFont(Theme::uiFont(8, false));
	setStyleSheet(QStringLiteral(
		"QFrame#QipSmileyPopup { background: #F0F0F0; border: 1px solid #6E8CAE; }"
		"QTabWidget::pane { border: 1px solid #A0A0A0; background: #FFFFFF; }"
		"QTabBar::tab { background: #E4E4E4; color: #000000; border: 1px solid #A0A0A0; padding: 3px 10px; font-family: 'Tahoma'; font-size: 8pt; }"
		"QTabBar::tab:selected { background: #FFFFFF; border-bottom-color: #FFFFFF; font-weight: bold; }"
	));

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(4, 4, 4, 4);
	root->setSpacing(3);

	_tabs = new QTabWidget(this);
	_tabs->addTab(buildKolobokTab(), QStringLiteral("Колобки"));
	_tabs->addTab(buildEmojiTab(), QStringLiteral("Эмодзи Telegram"));
	root->addWidget(_tabs, 1);

	_statusHint = new QLabel(QStringLiteral("Наведите на смайл (Shift+клик — вставить несколько)"), this);
	_statusHint->setFixedHeight(18);
	_statusHint->setStyleSheet(QStringLiteral(
		"QLabel { background: #EAEAEA; border: 1px solid #C0C0C0; color: #203040; padding: 0 5px; font-family: 'Tahoma'; font-size: 8pt; }"
	));
	root->addWidget(_statusHint);
}

QWidget *SmileyPickerPopup::buildKolobokTab() {
	auto *page = new QWidget(this);
	auto *lay = new QVBoxLayout(page);
	lay->setContentsMargins(2, 2, 2, 2);
	lay->setSpacing(2);

	const bool hasPack = _smilies && _smilies->hasPack();

	auto *scroll = new QScrollArea(page);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setStyleSheet(QStringLiteral("QScrollArea { background: #FFFFFF; }"));

	_kolobokGrid = new KolobokGridWidget(_smilies, scroll);
	scroll->setWidget(_kolobokGrid);
	connect(_kolobokGrid, &KolobokGridWidget::hoveredSmileyChanged, this, [this](const QString &title, const QString &code) {
		if (title.isEmpty()) {
			_statusHint->setText(QStringLiteral("Наведите на смайл (Shift+клик — вставить несколько)"));
		} else {
			_statusHint->setText(QStringLiteral("%1   %2").arg(title, code));
		}
	});
	connect(_kolobokGrid, &KolobokGridWidget::smileyActivated, this, [this](const QString &code, bool keepOpen) {
		Q_EMIT smileySelected(code, keepOpen);
		if (!keepOpen) close();
	});

	_emptyPackOverlay = new QWidget(page);
	auto *ovLay = new QVBoxLayout(_emptyPackOverlay);
	ovLay->setContentsMargins(12, 16, 12, 16);
	ovLay->setSpacing(8);
	ovLay->addStretch(1);

	auto *lbl = new QLabel(
		QStringLiteral("Пак анимированных смайлов Kolobok ещё не установлен.\nВы можете скачать его за пару секунд:"),
		_emptyPackOverlay);
	lbl->setAlignment(Qt::AlignCenter);
	lbl->setWordWrap(true);
	lbl->setStyleSheet(QStringLiteral("QLabel { color: #304050; }"));
	ovLay->addWidget(lbl);

	auto *btnSetup = new QipActionButton(QStringLiteral("Скачать и применить пак..."), _emptyPackOverlay);
	btnSetup->setFixedHeight(26);
	btnSetup->setIcon(Theme::icon(Theme::IconId::Smiley));
	connect(btnSetup, &QPushButton::clicked, this, [this] {
		close();
		Q_EMIT setupPackRequested();
	});
	ovLay->addWidget(btnSetup, 0, Qt::AlignCenter);

	// Fallback quick text smileys strip if user skips downloading the pack
	auto *fbRow = new QHBoxLayout();
	fbRow->setSpacing(2);
	const QStringList quick = SmileyManager::builtinFallbackCodes().mid(0, 6);
	for (const QString &code : quick) {
		auto *b = new QPushButton(code, _emptyPackOverlay);
		b->setFixedSize(42, 22);
		b->setFont(Theme::uiFont(8, false));
		connect(b, &QPushButton::clicked, this, [this, code] {
			Q_EMIT smileySelected(code, false);
			close();
		});
		fbRow->addWidget(b);
	}
	ovLay->addLayout(fbRow);
	ovLay->addStretch(1);

	scroll->setVisible(hasPack);
	_emptyPackOverlay->setVisible(!hasPack);
	lay->addWidget(scroll, 1);
	lay->addWidget(_emptyPackOverlay, 1);

	if (_smilies) {
		connect(_smilies, &SmileyManager::packReloaded, page, [this, scroll] {
			const bool nowHas = _smilies && _smilies->hasPack();
			scroll->setVisible(nowHas);
			_emptyPackOverlay->setVisible(!nowHas);
			_kolobokGrid->adjustSize();
		});
	}
	return page;
}

QWidget *SmileyPickerPopup::buildEmojiTab() {
	auto *page = new QWidget(this);
	auto *lay = new QVBoxLayout(page);
	lay->setContentsMargins(4, 4, 4, 4);
	lay->setSpacing(4);

	auto *catBar = new QHBoxLayout();
	catBar->setSpacing(3);
	const auto &cats = telegramEmojiCategories();
	for (int i = 0; i < cats.size(); ++i) {
		auto *btn = new QipActionButton(QString::fromUtf8(cats[i].name), page);
		btn->setFixedHeight(20);
		connect(btn, &QPushButton::clicked, this, [this, i] {
			populateEmojiCategory(i);
		});
		catBar->addWidget(btn);
	}
	catBar->addStretch(1);
	lay->addLayout(catBar);

	auto *scroll = new QScrollArea(page);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setStyleSheet(QStringLiteral("QScrollArea { background: #FFFFFF; }"));

	_emojiGridHolder = new QWidget(scroll);
	scroll->setWidget(_emojiGridHolder);
	lay->addWidget(scroll, 1);

	populateEmojiCategory(0);
	return page;
}

void SmileyPickerPopup::populateEmojiCategory(int catIndex) {
	if (!_emojiGridHolder) return;
	if (auto *oldLay = _emojiGridHolder->layout()) {
		while (auto *it = oldLay->takeAt(0)) {
			if (it->widget()) it->widget()->deleteLater();
			delete it;
		}
		delete oldLay;
	}
	const auto &cats = telegramEmojiCategories();
	if (catIndex < 0 || catIndex >= cats.size()) return;

	auto *grid = new QGridLayout(_emojiGridHolder);
	grid->setContentsMargins(2, 2, 2, 2);
	grid->setSpacing(2);

	QFont emojiFont(QStringLiteral("Segoe UI Emoji"), 12);
	const auto &items = cats[catIndex].items;
	constexpr int cols = 8;
	for (int i = 0; i < items.size(); ++i) {
		const QString em = items[i];
		auto *btn = new QPushButton(em, _emojiGridHolder);
		btn->setFixedSize(32, 28);
		btn->setFont(emojiFont);
		btn->setStyleSheet(QStringLiteral(
			"QPushButton { background: transparent; border: 1px solid transparent; }"
			"QPushButton:hover { background: #DAECFF; border: 1px solid #357EC9; }"
		));
		connect(btn, &QPushButton::clicked, this, [this, em] {
			const bool keepOpen = (QApplication::keyboardModifiers() & Qt::ShiftModifier);
			Q_EMIT smileySelected(em, keepOpen);
			if (!keepOpen) close();
		});
		grid->addWidget(btn, i / cols, i % cols);
	}
	grid->setRowStretch((items.size() + cols - 1) / cols, 1);
}

void SmileyPickerPopup::selectTab(int index) {
	if (_tabs && index >= 0 && index < _tabs->count()) {
		_tabs->setCurrentIndex(index);
	}
}

} // namespace Nostalgy
