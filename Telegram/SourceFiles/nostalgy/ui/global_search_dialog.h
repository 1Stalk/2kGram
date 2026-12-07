#pragma once

#include "nostalgy/model/types.h"

#include <QtWidgets/QDialog>

class QLabel;
class QLineEdit;
class QListWidget;

namespace Nostalgy {

class IShellBackend;

// QIP 2005 styled Telegram Global Search dialog (@username, channels, groups, contacts)
class GlobalSearchDialog : public QDialog {
	Q_OBJECT

public:
	explicit GlobalSearchDialog(IShellBackend *backend, QWidget *parent = nullptr);
	~GlobalSearchDialog() override = default;

Q_SIGNALS:
	void openChatRequested(const ChatKey &chat);
	void openPeerInfoRequested(PeerKey peerId);

private:
	void setupUi();
	void runSearch();
	void populateResults(const QString &query, const QVector<ContactItem> &results);

	IShellBackend *_backend = nullptr;
	QLineEdit *_queryEdit = nullptr;
	QLabel *_statusLabel = nullptr;
	QListWidget *_resultsList = nullptr;
};

} // namespace Nostalgy
