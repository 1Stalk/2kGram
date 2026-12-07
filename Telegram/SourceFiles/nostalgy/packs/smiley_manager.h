#pragma once

#include <QtCore/QElapsedTimer>
#include <QtCore/QHash>
#include <QtCore/QObject>
#include <QtCore/QSet>
#include <QtCore/QSize>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QTimer>
#include <QtCore/QVector>
#include <QtGui/QImage>

class QTextDocument;

namespace Nostalgy {

struct SmileyFrame {
	QImage image;
	int delayMs = 80;
};

struct SmileyEntry {
	QString id;           // e.g. "ab"
	QString title;        // e.g. "Улыбка"
	QString primaryCode;  // e.g. ":-)"
	QStringList codes;    // e.g. { ":-)", ":)", "=)" }
	QString unicodeEmoji; // e.g. "😊"
	QSize size;
	QVector<SmileyFrame> frames;
	int currentFrame = 0;
	int accumMs = 0;
};

class SmileyManager final : public QObject {
	Q_OBJECT

public:
	explicit SmileyManager(QObject *parent = nullptr);
	~SmileyManager() override = default;

	bool loadFromDirectory(const QString &dirPath);
	void clear();

	[[nodiscard]] bool hasPack() const { return !_entries.isEmpty(); }
	[[nodiscard]] int count() const { return _entries.size(); }
	[[nodiscard]] QString packDirectory() const { return _packDir; }
	[[nodiscard]] const QVector<SmileyEntry> &entries() const { return _entries; }

	[[nodiscard]] const SmileyEntry *entryById(const QString &id) const;
	[[nodiscard]] QImage currentImage(const QString &id) const;
	[[nodiscard]] static QString resourceUri(const QString &id);

	// Registers all animated smiley frames referenced by `usedIds` into `doc`.
	void registerResources(QTextDocument *doc, const QSet<QString> &usedIds) const;

	// Renders plain message text to HTML replacing Kolobok codes (and optionally Unicode emoji)
	// with <img src='nostalgy-smiley://<id>'/> tags. Preserves http(s)/tg links intact.
	[[nodiscard]] QString renderTextHtml(
		const QString &plainText,
		bool renderUnicodeAsKolobok,
		QSet<QString> *usedIdsOut) const;

	// Converts QIP text codes (e.g. ":-)") into Unicode emoji ("😊") for sending to standard Telegram clients.
	[[nodiscard]] QString convertCodesToUnicodeEmoji(const QString &plainText) const;

	// Ref-counted animation driver: stops timer completely when refCount == 0.
	void acquireAnimator();
	void releaseAnimator();

	// Fallback classic codes when no pack is downloaded yet
	[[nodiscard]] static QStringList builtinFallbackCodes();

Q_SIGNALS:
	void packReloaded();
	void frameTick(const QSet<QString> &changedIds);

private:
	struct MatchToken {
		QString pattern;
		int entryIndex = -1;
		bool isUnicode = false;
	};

	void onAnimTick();
	void rebuildMatchTables();
	void loadFromDefineIni(const QString &dirPath, const QString &iniPath);
	void loadFromPackJson(const QString &dirPath, const QString &jsonPath);
	void loadGifEntry(SmileyEntry &entry, const QString &filePath);

	QString _packDir;
	QVector<SmileyEntry> _entries;
	QHash<QString, int> _idToIndex;
	QVector<MatchToken> _codeTokens;
	QVector<MatchToken> _emojiTokens;

	QTimer _animTimer;
	QElapsedTimer _tickClock;
	int _animatorRefs = 0;
};

} // namespace Nostalgy
