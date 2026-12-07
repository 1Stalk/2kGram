#include "nostalgy/ui/user_details_dialog.h"

#include "nostalgy/ui/theme.h"
#include "nostalgy/ui/widgets.h"

#include <QtWidgets/QFormLayout>
#include <QtWidgets/QFrame>
#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QVBoxLayout>

namespace Nostalgy {
namespace {

QWidget *makeSummaryPage(const ContactItem &c) {
	auto *box = new QGroupBox(QStringLiteral("Суммарно"));
	box->setFont(Theme::uiFont(8, true));
	auto *lay = new QVBoxLayout(box);
	lay->setContentsMargins(10, 12, 10, 10);
	lay->setSpacing(6);

	const QString handle = c.username.isEmpty() ? QString::number(c.peerId) : c.username;
	auto *uidLbl = new QLabel(
		QStringLiteral("<b>User ID: %1</b> (%2)").arg(handle.toHtmlEscaped(), Theme::statusLabelRu(c.status).toHtmlEscaped()),
		box);
	uidLbl->setFont(Theme::uiFont(8, false));
	lay->addWidget(uidLbl);

	auto *line = new QFrame(box);
	line->setFrameShape(QFrame::HLine);
	line->setFrameShadow(QFrame::Sunken);
	lay->addWidget(line);

	auto *nameLbl = new QLabel(QStringLiteral("<b>Имя:</b> %1").arg(c.displayName.toHtmlEscaped()), box);
	nameLbl->setFont(Theme::uiFont(8, false));
	lay->addWidget(nameLbl);

	if (!c.statusText.isEmpty()) {
		auto *stLbl = new QLabel(QStringLiteral("<b>Статус:</b> %1").arg(c.statusText.toHtmlEscaped()), box);
		stLbl->setFont(Theme::uiFont(8, false));
		stLbl->setWordWrap(true);
		lay->addWidget(stLbl);
	}
	if (!c.about.isEmpty()) {
		auto *bioLbl = new QLabel(QStringLiteral("<b>О себе:</b> %1").arg(c.about.toHtmlEscaped()), box);
		bioLbl->setFont(Theme::uiFont(8, false));
		bioLbl->setWordWrap(true);
		lay->addWidget(bioLbl);
	}
	lay->addStretch(1);
	return box;
}

QWidget *makeKeyValuePage(const QString &title, const QVector<QPair<QString, QString>> &rows) {
	auto *box = new QGroupBox(title);
	box->setFont(Theme::uiFont(8, true));
	auto *form = new QFormLayout(box);
	form->setContentsMargins(12, 14, 12, 12);
	form->setSpacing(8);
	for (const auto &row : rows) {
		auto *k = new QLabel(row.first, box);
		k->setFont(Theme::uiFont(8, false));
		auto *v = new QLabel(row.second.isEmpty() ? QStringLiteral("—") : row.second, box);
		v->setFont(Theme::uiFont(8, false));
		v->setStyleSheet(QStringLiteral("QLabel { background: #FFFFFF; border: 1px solid #B0B0B0; padding: 2px 6px; color: #000000; }"));
		form->addRow(k, v);
	}
	return box;
}

} // namespace

UserDetailsDialog::UserDetailsDialog(const ContactItem &contact, QWidget *parent)
: QDialog(parent)
, _contact(contact) {
	setupUi();
}

void UserDetailsDialog::setupUi() {
	const QString handle = _contact.username.isEmpty() ? QString::number(_contact.peerId) : _contact.username;
	setWindowTitle(QStringLiteral("Информация о контакте: %1 - [User ID: %2]").arg(_contact.displayName, handle));
	setWindowIcon(Theme::icon(Theme::IconId::UserInfo));
	resize(470, 320);
	setMinimumSize(430, 290);
	setFont(Theme::uiFont(8, false));
	Theme::forceLightTitleBar(this);

	setStyleSheet(QStringLiteral(
		"QDialog { background: #F0F0F0; color: #000000; }"
		"QGroupBox { color: #000000; border: 1px solid #C0C0C0; margin-top: 8px; padding-top: 6px; }"
		"QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 3px; }"
		"QLabel { color: #000000; }"
		"QListWidget { background: #FFFFFF; color: #000000; border: 1px solid #A0A0A0; font-family: 'Tahoma'; font-size: 8pt; }"
		"QListWidget::item { height: 22px; padding-left: 4px; }"
		"QListWidget::item:selected { background: #C8E2FC; color: #000000; border: 1px solid #357EC9; }"
	));

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(8, 8, 8, 8);
	root->setSpacing(8);

	auto *body = new QHBoxLayout();
	body->setSpacing(10);

	// Left column: avatar box + 7 section tabs
	auto *leftCol = new QVBoxLayout();
	leftCol->setSpacing(8);

	auto *avatarHolder = new QHBoxLayout();
	avatarHolder->addStretch(1);
	auto *avatarBox = new QLabel(this);
	avatarBox->setFixedSize(56, 56);
	avatarBox->setAlignment(Qt::AlignCenter);
	avatarBox->setStyleSheet(QStringLiteral("QLabel { background: #FFFFFF; border: 1px solid #C0C0C0; }"));
	avatarBox->setPixmap(Theme::iconPixmap(Theme::IconId::AppLogoLarge, 48));
	avatarHolder->addWidget(avatarBox);
	avatarHolder->addStretch(1);
	leftCol->addLayout(avatarHolder);

	_navList = new QListWidget(this);
	_navList->setFixedWidth(124);
	_navList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	_navList->setIconSize(QSize(16, 16));
	_navList->addItem(new QListWidgetItem(Theme::icon(Theme::IconId::DetailsSummary), QStringLiteral("Суммарно")));
	_navList->addItem(new QListWidgetItem(Theme::icon(Theme::IconId::DetailsGeneral), QStringLiteral("Общие")));
	_navList->addItem(new QListWidgetItem(Theme::icon(Theme::IconId::DetailsHome), QStringLiteral("Дом")));
	_navList->addItem(new QListWidgetItem(Theme::icon(Theme::IconId::DetailsWork), QStringLiteral("Работа")));
	_navList->addItem(new QListWidgetItem(Theme::icon(Theme::IconId::DetailsPersonal), QStringLiteral("Личное")));
	_navList->addItem(new QListWidgetItem(Theme::icon(Theme::IconId::DetailsAdditional), QStringLiteral("Дополнительно")));
	_navList->addItem(new QListWidgetItem(Theme::icon(Theme::IconId::DetailsUnique), QStringLiteral("Уникальные")));
	leftCol->addWidget(_navList, 1);

	body->addLayout(leftCol);

	// Right stack
	_pages = new QStackedWidget(this);
	_pages->addWidget(makeSummaryPage(_contact));
	_pages->addWidget(makeKeyValuePage(QStringLiteral("Общие"), {
		{ QStringLiteral("Имя:"), _contact.displayName },
		{ QStringLiteral("Ник / ID:"), handle },
		{ QStringLiteral("Группа:"), _contact.groupName },
	}));
	_pages->addWidget(makeKeyValuePage(QStringLiteral("Дом"), {
		{ QStringLiteral("Город:"), _contact.city },
	}));
	_pages->addWidget(makeKeyValuePage(QStringLiteral("Работа"), {
		{ QStringLiteral("Компания:"), _contact.company },
		{ QStringLiteral("Должность:"), _contact.role },
	}));
	_pages->addWidget(makeKeyValuePage(QStringLiteral("Личное"), {
		{ QStringLiteral("О себе:"), _contact.about },
	}));
	_pages->addWidget(makeKeyValuePage(QStringLiteral("Дополнительно"), {
		{ QStringLiteral("Статус:"), Theme::statusLabelRu(_contact.status) },
	}));
	_pages->addWidget(makeKeyValuePage(QStringLiteral("Уникальные (AyuGram)"), {
		{ QStringLiteral("Telegram Peer ID:"), QString::number(_contact.peerId) },
	}));
	body->addWidget(_pages, 1);

	connect(_navList, &QListWidget::currentRowChanged, _pages, &QStackedWidget::setCurrentIndex);
	_navList->setCurrentRow(0);

	root->addLayout(body, 1);

	// Bottom buttons
	auto *buttons = new QHBoxLayout();
	buttons->setSpacing(6);

	auto *btnRefresh = new QipActionButton(QStringLiteral("Запрос данных"), this);
	btnRefresh->setFixedWidth(112);
	btnRefresh->setIcon(Theme::icon(Theme::IconId::OnlineFilter));
	buttons->addWidget(btnRefresh);

	buttons->addStretch(1);

	auto *btnSave = new QipActionButton(QStringLiteral("Сохранить"), this);
	btnSave->setFixedWidth(88);
	btnSave->setIcon(Theme::icon(Theme::IconId::SaveChat));
	connect(btnSave, &QPushButton::clicked, this, &QDialog::accept);
	buttons->addWidget(btnSave);

	auto *btnClose = new QipActionButton(QStringLiteral("Закрыть"), this);
	btnClose->setFixedWidth(82);
	btnClose->setIcon(Theme::icon(Theme::IconId::CloseBtn));
	connect(btnClose, &QPushButton::clicked, this, &QDialog::reject);
	buttons->addWidget(btnClose);

	root->addLayout(buttons);
}

} // namespace Nostalgy
