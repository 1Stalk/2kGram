#pragma once

#include "nostalgy/model/types.h"

#include <QtWidgets/QDialog>

class QListWidget;
class QStackedWidget;

namespace Nostalgy {

// Classic QIP 2010 User Details dialog (TFRMDETS)
class UserDetailsDialog : public QDialog {
	Q_OBJECT

public:
	explicit UserDetailsDialog(const ContactItem &contact, QWidget *parent = nullptr);
	~UserDetailsDialog() override = default;

private:
	void setupUi();

	ContactItem _contact;
	QListWidget *_navList = nullptr;
	QStackedWidget *_pages = nullptr;
};

} // namespace Nostalgy
