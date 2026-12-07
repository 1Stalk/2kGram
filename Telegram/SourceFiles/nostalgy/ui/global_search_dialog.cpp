#include "nostalgy/ui/global_search_dialog.h"

#include "nostalgy/model/shell_backend.h"
#include "nostalgy/ui/theme.h"
#include "nostalgy/ui/widgets.h"

#include <QtWidgets/QGroupBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QVBoxLayout>

namespace Nostalgy {
namespace {
constexpr int kSearchPeerRole = Qt::UserRole + 1;
} // namespace

GlobalSearchDialog::GlobalSearchDialog(IShellBackend *backend, QWidget *parent)
: QDialog(parent)
, _backend(backend) {
	setupUi();
	if (_backend) {
		connect(_backend, &IShellBackend::globalSearchResults, this, &GlobalSearchDialog::populateResults);
	}
}

void GlobalSearchDialog::setupUi() {
	setWindowTitle(QStringLiteral("Найти контакт / канал в Telegram"));
	setWindowIcon(Theme::icon(Theme::IconId::AddContact));
	resize(400, 390);
	setMinimumSize(360, 320);
	setFont(Theme::uiFont(8, false));
	Theme::forceLightTitleBar(this);

	setStyleSheet(QStringLiteral(
		"QDialog { background: #F0F0F0; color: #000000; }"
		"QGroupBox { color: #000000; font-weight: bold; border: 1px solid #C0C0C0; margin-top: 8px; padding-top: 6px; }"
		"QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 4px; }"
		"QLabel { color: #000000; font-weight: normal; }"
		"QLineEdit { background: #FFFFFF; color: #000000; border: 1px solid #A0A0A0; padding: 2px 6px; font-family: 'Tahoma'; font-size: 8.5pt; }"
		"QListWidget { background: #FFFFFF; color: #000000; border: 1px solid #A0A0A0; font-family: 'Tahoma'; font-size: 8pt; }"
		"QListWidget::item { height: 22px; padding-left: 4px; }"
		"QListWidget::item:selected { background: #C8E2FC; color: #000000; border: 1px solid #357EC9; }"
	));

	auto *root = new QVBoxLayout(this);
	root->setContentsMargins(8, 8, 8, 8);
	root->setSpacing(6);

	auto *gb = new QGroupBox(QStringLiteral("Глобальный поиск Telegram"), this);
	auto *gbLay = new QVBoxLayout(gb);
	gbLay->setContentsMargins(8, 10, 8, 8);
	gbLay->setSpacing(6);

	auto *inpRow = new QHBoxLayout();
	inpRow->setSpacing(4);
	_queryEdit = new QLineEdit(gb);
	_queryEdit->setPlaceholderText(QStringLiteral("@username или название канала/группы..."));
	connect(_queryEdit, &QLineEdit::returnPressed, this, &GlobalSearchDialog::runSearch);
	inpRow->addWidget(_queryEdit, 1);

	auto *btnFind = new QipActionButton(QStringLiteral("Найти"), gb);
	btnFind->setFixedWidth(78);
	btnFind->setIcon(Theme::icon(Theme::IconId::Search));
	connect(btnFind, &QPushButton::clicked, this, &GlobalSearchDialog::runSearch);
	inpRow->addWidget(btnFind);
	gbLay->addLayout(inpRow);

	_statusLabel = new QLabel(QStringLiteral("Введите @username (минимум 3 символа) для поиска."), gb);
	_statusLabel->setStyleSheet(QStringLiteral("QLabel { color: #506478; }"));
	gbLay->addWidget(_statusLabel);

	_resultsList = new QListWidget(gb);
	_resultsList->setIconSize(QSize(16, 16));
	connect(_resultsList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *it) {
		if (!it) return;
		const PeerKey pid = it->data(kSearchPeerRole).toULongLong();
		if (pid != 0) {
			Q_EMIT openChatRequested(ChatKey{ pid, 0 });
			accept();
		}
	});
	gbLay->addWidget(_resultsList, 1);
	root->addWidget(gb, 1);

	auto *foot = new QHBoxLayout();
	foot->setSpacing(6);
	auto *btnOpen = new QipActionButton(QStringLiteral("Открыть чат"), this);
	btnOpen->setFixedWidth(104);
	btnOpen->setIcon(Theme::icon(Theme::IconId::SendBtn));
	connect(btnOpen, &QPushButton::clicked, this, [this] {
		if (auto *it = _resultsList->currentItem()) {
			const PeerKey pid = it->data(kSearchPeerRole).toULongLong();
			if (pid != 0) {
				Q_EMIT openChatRequested(ChatKey{ pid, 0 });
				accept();
			}
		}
	});
	foot->addWidget(btnOpen);

	auto *btnInfo = new QipActionButton(QStringLiteral("Профиль"), this);
	btnInfo->setFixedWidth(92);
	btnInfo->setIcon(Theme::icon(Theme::IconId::UserInfo));
	connect(btnInfo, &QPushButton::clicked, this, [this] {
		if (auto *it = _resultsList->currentItem()) {
			const PeerKey pid = it->data(kSearchPeerRole).toULongLong();
			if (pid != 0) {
				Q_EMIT openPeerInfoRequested(pid);
			}
		}
	});
	foot->addWidget(btnInfo);

	foot->addStretch(1);

	auto *btnClose = new QipActionButton(QStringLiteral("Закрыть"), this);
	btnClose->setFixedWidth(84);
	btnClose->setIcon(Theme::icon(Theme::IconId::CloseBtn));
	connect(btnClose, &QPushButton::clicked, this, &QDialog::reject);
	foot->addWidget(btnClose);
	root->addLayout(foot);
}

void GlobalSearchDialog::runSearch() {
	const QString q = _queryEdit->text().trimmed();
	if (q.size() < 3) {
		_statusLabel->setText(QStringLiteral("Введите минимум 3 символа."));
		return;
	}
	_resultsList->clear();
	_statusLabel->setText(QStringLiteral("Поиск «%1»...").arg(q));
	if (_backend) {
		_backend->searchGlobalPeers(q);
	}
}

void GlobalSearchDialog::populateResults(const QString &query, const QVector<ContactItem> &results) {
	_resultsList->clear();
	if (results.isEmpty()) {
		_statusLabel->setText(QStringLiteral("По запросу «%1» ничего не найдено.").arg(query));
		return;
	}
	_statusLabel->setText(QStringLiteral("Найдено: %1").arg(results.size()));
	for (const auto &c : results) {
		QString label = c.displayName;
		if (!c.username.isEmpty()) {
			label += QStringLiteral(" (%1)").arg(c.username);
		}
		if (c.kind == ContactKind::Channel) {
			label += QStringLiteral(" [Канал]");
		} else if (c.kind == ContactKind::Group) {
			label += QStringLiteral(" [Группа]");
		} else if (c.kind == ContactKind::Bot) {
			label += QStringLiteral(" [Бот]");
		}
		auto *it = new QListWidgetItem(Theme::icon(Theme::statusIconId(c.status)), label);
		it->setData(kSearchPeerRole, QVariant::fromValue<qulonglong>(c.peerId));
		_resultsList->addItem(it);
	}
}

} // namespace Nostalgy
