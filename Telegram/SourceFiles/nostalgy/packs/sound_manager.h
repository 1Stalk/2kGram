#pragma once

#include <QtCore/QHash>
#include <QtCore/QObject>
#include <QtCore/QString>
#include <functional>

namespace Nostalgy {

enum class SoundEvent {
	IncomingMessage,
	OutgoingMessage,
	ContactOnline,
	Startup,
};

struct SoundPolicy {
	bool masterEnabled = true;
	bool incomingEnabled = true;
	bool useUhOhIncoming = true; // true = sndUhOh.wav (ICQ), false = sndIncMsg.wav (QIP 2010)
	bool outgoingEnabled = true;
	bool onlineEnabled = false; // Выключен по умолчанию
	bool startupEnabled = true;
};

class SoundManager final : public QObject {
	Q_OBJECT

public:
	explicit SoundManager(QObject *parent = nullptr);
	~SoundManager() override = default;

	bool loadFromDirectory(const QString &dirPath);
	void clear();

	void setPolicy(const SoundPolicy &policy);
	[[nodiscard]] SoundPolicy policy() const { return _policy; }
	void setUseUhOhIncoming(bool useUhOh);
	[[nodiscard]] bool useUhOhIncoming() const { return _policy.useUhOhIncoming; }

	// Optional player callback (e.g., Media::Audio::Track in live AyuGramBackend).
	// Falls back to Win32 PlaySoundW for .wav files when unset (e.g. in Sandbox).
	void setPlaybackHandler(std::function<void(const QString &filePath)> handler);

	[[nodiscard]] bool hasPack() const { return !_eventFiles.isEmpty() || !_incomingUhOhFile.isEmpty() || !_incomingQipFile.isEmpty(); }
	[[nodiscard]] bool hasIncomingUhOh() const { return !_incomingUhOhFile.isEmpty(); }
	[[nodiscard]] bool hasIncomingQip() const { return !_incomingQipFile.isEmpty(); }
	[[nodiscard]] QString packDirectory() const { return _packDir; }
	[[nodiscard]] QString fileForEvent(SoundEvent ev) const;
	[[nodiscard]] bool isEventEnabled(SoundEvent ev) const;

	void play(SoundEvent ev, bool forcePreview = false);
	void playIncomingVariant(bool useUhOh, bool forcePreview = true);

Q_SIGNALS:
	void packReloaded();

private:
	void playFile(const QString &path);

	QString _packDir;
	QHash<int, QString> _eventFiles;
	QString _incomingUhOhFile;
	QString _incomingQipFile;
	SoundPolicy _policy;
	std::function<void(const QString &filePath)> _playbackHandler;
};

} // namespace Nostalgy
