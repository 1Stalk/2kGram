#include "nostalgy/packs/sound_manager.h"

#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFile>

#ifdef Q_OS_WIN
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <mmsystem.h>
#endif

namespace Nostalgy {
namespace {

QString findMatchingSoundFile(const QHash<QString, QString> &byLowerName, const QStringList &candidates) {
	for (const QString &name : candidates) {
		const auto it = byLowerName.constFind(name);
		if (it != byLowerName.constEnd()) {
			return it.value();
		}
	}
	return QString();
}

} // namespace

SoundManager::SoundManager(QObject *parent)
: QObject(parent) {
}

void SoundManager::setPlaybackHandler(std::function<void(const QString &)> handler) {
	_playbackHandler = std::move(handler);
}

void SoundManager::setPolicy(const SoundPolicy &policy) {
	_policy = policy;
}

void SoundManager::setUseUhOhIncoming(bool useUhOh) {
	_policy.useUhOhIncoming = useUhOh;
}

void SoundManager::clear() {
	_packDir.clear();
	_eventFiles.clear();
	_incomingUhOhFile.clear();
	_incomingQipFile.clear();
	Q_EMIT packReloaded();
}

bool SoundManager::loadFromDirectory(const QString &dirPath) {
	const QString clean = QDir::cleanPath(dirPath);
	_packDir = clean;
	_eventFiles.clear();
	_incomingUhOhFile.clear();
	_incomingQipFile.clear();
	if (clean.isEmpty() || !QDir(clean).exists()) {
		Q_EMIT packReloaded();
		return false;
	}

	QHash<QString, QString> filesByName;
	QDirIterator it(clean, QDir::Files, QDirIterator::Subdirectories);
	while (it.hasNext()) {
		it.next();
		const auto fi = it.fileInfo();
		const QString ext = fi.suffix().toLower();
		if (ext == QLatin1String("wav") || ext == QLatin1String("mp3") || ext == QLatin1String("ogg")) {
			filesByName.insert(fi.fileName().toLower(), fi.absoluteFilePath());
			filesByName.insert(fi.completeBaseName().toLower(), fi.absoluteFilePath());
		}
	}

	_incomingUhOhFile = findMatchingSoundFile(filesByName, {
		QStringLiteral("snduhoh"), QStringLiteral("uhoh"), QStringLiteral("uh-oh"),
	});
	_incomingQipFile = findMatchingSoundFile(filesByName, {
		QStringLiteral("sndincmsg"), QStringLiteral("incmsg"), QStringLiteral("msg_incoming"),
	});

	const auto mapEvent = [&](SoundEvent ev, const QStringList &names) {
		const QString path = findMatchingSoundFile(filesByName, names);
		if (!path.isEmpty()) {
			_eventFiles.insert(static_cast<int>(ev), path);
		}
	};

	mapEvent(SoundEvent::OutgoingMessage, { QStringLiteral("sndmsgsent"), QStringLiteral("msgsent"), QStringLiteral("msg_outgoing") });
	mapEvent(SoundEvent::ContactOnline,   { QStringLiteral("sndonline"), QStringLiteral("online") });
	mapEvent(SoundEvent::Startup,         { QStringLiteral("sndstartup"), QStringLiteral("startup") });

	Q_EMIT packReloaded();
	return hasPack();
}

QString SoundManager::fileForEvent(SoundEvent ev) const {
	if (ev == SoundEvent::IncomingMessage) {
		if (_policy.useUhOhIncoming && !_incomingUhOhFile.isEmpty()) {
			return _incomingUhOhFile;
		}
		if (!_incomingQipFile.isEmpty()) {
			return _incomingQipFile;
		}
		return _incomingUhOhFile;
	}
	return _eventFiles.value(static_cast<int>(ev));
}

bool SoundManager::isEventEnabled(SoundEvent ev) const {
	if (!_policy.masterEnabled) return false;
	switch (ev) {
	case SoundEvent::IncomingMessage: return _policy.incomingEnabled;
	case SoundEvent::OutgoingMessage: return _policy.outgoingEnabled;
	case SoundEvent::ContactOnline:   return _policy.onlineEnabled;
	case SoundEvent::Startup:         return _policy.startupEnabled;
	}
	return false;
}

void SoundManager::play(SoundEvent ev, bool forcePreview) {
	if (!forcePreview && !isEventEnabled(ev)) {
		return;
	}
	playFile(fileForEvent(ev));
}

void SoundManager::playIncomingVariant(bool useUhOh, bool forcePreview) {
	if (!forcePreview && !isEventEnabled(SoundEvent::IncomingMessage)) {
		return;
	}
	const QString path = useUhOh
		? (!_incomingUhOhFile.isEmpty() ? _incomingUhOhFile : _incomingQipFile)
		: (!_incomingQipFile.isEmpty() ? _incomingQipFile : _incomingUhOhFile);
	playFile(path);
}

void SoundManager::playFile(const QString &path) {
	if (path.isEmpty() || !QFile::exists(path)) {
		return;
	}
	if (_playbackHandler) {
		_playbackHandler(path);
		return;
	}
#ifdef Q_OS_WIN
	if (path.endsWith(QStringLiteral(".wav"), Qt::CaseInsensitive)) {
		const std::wstring wpath = QDir::toNativeSeparators(path).toStdWString();
		::PlaySoundW(wpath.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT);
	}
#endif
}

} // namespace Nostalgy
