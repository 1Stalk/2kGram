#pragma once

#include "nostalgy/model/types.h"

#include <QtWidgets/QDialog>
#include <optional>

namespace Nostalgy {

class ProxyConfirmDialog : public QDialog {
	Q_OBJECT

public:
	explicit ProxyConfirmDialog(const ProxyServerItem &item, QWidget *parent = nullptr);

	[[nodiscard]] const ProxyServerItem &proxyItem() const { return _item; }

	// Parses tg://proxy?..., tg://socks?..., https://t.me/proxy?..., https://t.me/socks?...
	[[nodiscard]] static std::optional<ProxyServerItem> parseProxyUrl(const QString &rawLink);
	[[nodiscard]] static bool isProxyUrl(const QString &rawLink);

private:
	void setupUi();

	ProxyServerItem _item;
};

} // namespace Nostalgy
