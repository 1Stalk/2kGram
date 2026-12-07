#pragma once

#include <QtWidgets/QDialog>

class QGroupBox;
class QLabel;
class QProgressBar;
class QRadioButton;

namespace Nostalgy {

class PackManager;
class QipActionButton;
class SoundManager;

// Compact first-run wizard for downloading/installing custom Kolobok smiley & QIP 2010 sound packs.
class PackSetupDialog final : public QDialog {
	Q_OBJECT

public:
	explicit PackSetupDialog(
		PackManager *packManager,
		SoundManager *soundManager = nullptr,
		QWidget *parent = nullptr);
	~PackSetupDialog() override = default;

Q_SIGNALS:
	void incomingSoundVariantChanged(bool useUhOh);

private:
	void setupUi();
	void refreshStatusLabel();
	void setBusyUi(bool busy);

	PackManager *_packManager = nullptr;
	SoundManager *_soundManager = nullptr;
	QLabel *_statusBanner = nullptr;
	QLabel *_progressLabel = nullptr;
	QProgressBar *_progressBar = nullptr;
	QGroupBox *_soundStyleBox = nullptr;
	QRadioButton *_rbUhOh = nullptr;
	QRadioButton *_rbQipSwish = nullptr;
	QipActionButton *_btnDownload = nullptr;
	QipActionButton *_btnLocalZip = nullptr;
	QipActionButton *_btnClose = nullptr;
};

} // namespace Nostalgy
