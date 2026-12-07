#pragma once

#include <QtWidgets/QFrame>

class QLabel;
class QTabWidget;

namespace Nostalgy {

class QipActionButton;
class SmileyManager;

class KolobokGridWidget final : public QWidget {
	Q_OBJECT

public:
	explicit KolobokGridWidget(SmileyManager *smilies, QWidget *parent = nullptr);
	~KolobokGridWidget() override;

	[[nodiscard]] QSize sizeHint() const override;

Q_SIGNALS:
	void hoveredSmileyChanged(const QString &title, const QString &code);
	void smileyActivated(const QString &code, bool keepOpen);

protected:
	void paintEvent(QPaintEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void leaveEvent(QEvent *event) override;
	void showEvent(QShowEvent *event) override;
	void hideEvent(QHideEvent *event) override;

private:
	int indexAt(const QPoint &pos) const;
	void updateAnimatorAttachment(bool active);

	SmileyManager *_smilies = nullptr;
	int _hoverIdx = -1;
	int _cols = 8;
	int _cellW = 35;
	int _cellH = 30;
	bool _animatorAcquired = false;
};

// Classic QIP 2010 popup (TfrmSmiles): Tab 1 = Animated Koloboks, Tab 2 = Standard Telegram Emoji
class SmileyPickerPopup final : public QFrame {
	Q_OBJECT

public:
	explicit SmileyPickerPopup(SmileyManager *smilies, QWidget *parent = nullptr);
	~SmileyPickerPopup() override = default;

	void selectTab(int index);

Q_SIGNALS:
	void smileySelected(const QString &textToInsert, bool keepOpen);
	void setupPackRequested();

private:
	void setupUi();
	QWidget *buildKolobokTab();
	QWidget *buildEmojiTab();
	void populateEmojiCategory(int catIndex);

	SmileyManager *_smilies = nullptr;
	QTabWidget *_tabs = nullptr;
	KolobokGridWidget *_kolobokGrid = nullptr;
	QWidget *_emptyPackOverlay = nullptr;
	QLabel *_statusHint = nullptr;
	QWidget *_emojiGridHolder = nullptr;
};

} // namespace Nostalgy
