#pragma once

#include "nostalgy/model/types.h"

#include <QtCore/QHash>
#include <QtWidgets/QDialog>

class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QRadioButton;

namespace Nostalgy {

class IShellBackend;
class QipGradientTextBrowser;
class QipScrollDownButton;
class SmileyManager;

// Classic QIP 2010 Message History dialog (TFRMHISTNEW) with AyuGram Deleted/Edited filter
class MessageHistoryDialog : public QDialog {
	Q_OBJECT

public:
	MessageHistoryDialog(
		IShellBackend *backend,
		PeerKey initialPeer = 0,
		QWidget *parent = nullptr,
		const SmileyManager *smilies = nullptr,
		bool renderUnicodeAsKolobok = true);
	~MessageHistoryDialog() override = default;

	void selectPeer(PeerKey peerId);

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void setupUi();
	void populateContacts();
	void reloadHistory();
	void findNext();
	void saveHistoryToFile();
	void repositionScrollDownButton();
	void updateScrollDownButtonVisibility();
	void scrollToBottom();
	void showHistoryContextMenu(const QPoint &pos);
	[[nodiscard]] MessageKey messageIdAtDocPosition(int docPos) const;

	IShellBackend *_backend = nullptr;
	const SmileyManager *_smilies = nullptr;
	bool _renderUnicodeAsKolobok = true;
	PeerKey _currentPeer = 0;
	bool _reloadingHistory = false;
	MessageKey _lastOldestMsgId = 0;
	QHash<MessageKey, MessageItem> _renderedMessages;

	QLineEdit *_contactFilter = nullptr;
	QCheckBox *_cbOnlyDeleted = nullptr;
	QListWidget *_contactList = nullptr;

	QCheckBox *_cbWholeWord = nullptr;
	QCheckBox *_cbCaseSensitive = nullptr;
	QRadioButton *_rbUp = nullptr;
	QRadioButton *_rbDown = nullptr;
	QLineEdit *_searchEdit = nullptr;
	QLabel *_searchStatus = nullptr;

	QipGradientTextBrowser *_historyView = nullptr;
	QipScrollDownButton *_scrollDownBtn = nullptr;
	QLabel *_countLabel = nullptr;
};

} // namespace Nostalgy
