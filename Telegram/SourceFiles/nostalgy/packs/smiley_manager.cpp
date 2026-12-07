#include "nostalgy/packs/smiley_manager.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QUrl>
#include <QtGui/QImageReader>
#include <QtGui/QTextDocument>

#include <algorithm>

namespace Nostalgy {
namespace {

struct BuiltinMeta {
	const char *primaryCode;
	const char *unicodeEmoji;
	const char *titleRu;
};

// Mapping from QIP Infium / QIP 2010 canonical smileys to Unicode Emoji & Russian names.
const QVector<BuiltinMeta> &builtinMetaTable() {
	static const QVector<BuiltinMeta> table = {
		{ "O:-)",        "😇", "Ангел" },
		{ ":-)",         "😊", "Улыбка" },
		{ ":-(",         "😞", "Грусть" },
		{ ";-)",         "😉", "Подмигивает" },
		{ ":-P",         "😛", "Язык" },
		{ "8-)",         "😎", "Крутой" },
		{ ":-D",         "😄", "Смех" },
		{ ":-[",         "😳", "Смущение" },
		{ "=-O",         "😲", "Шок" },
		{ ":-*",         "😘", "Поцелуй" },
		{ ":'(",         "😢", "Плачет" },
		{ ":-X",         "🤐", "Молчу" },
		{ ">:o",         "😡", "Злой" },
		{ ":-|",         "😐", "Равнодушие" },
		{ ":-\\",        "😕", "Озадачен" },
		{ "*JOKINGLY*",  "😜", "Шучу" },
		{ "]:->",        "😈", "Чёртик" },
		{ "[:-}",        "🎧", "Музыка" },
		{ "*KISSED*",    "😚", "Зацелован" },
		{ ":-!",         "🤢", "Фу" },
		{ "*TIRED*",     "😴", "Устал" },
		{ "*STOP*",      "🛑", "Стоп" },
		{ "*KISSING*",   "😗", "Чмок" },
		{ "@}->--",      "🌹", "Роза" },
		{ "*THUMBS UP*", "👍", "Класс" },
		{ "*DRINK*",     "🍻", "Выпьем" },
		{ "*IN LOVE*",   "😍", "Влюблён" },
		{ "@=",          "💣", "Бомба" },
		{ "*HELP*",      "🆘", "Помогите" },
		{ "\\m/",        "🤘", "Рок" },
		{ ":-$",         "🤑", "Довольный" },
		{ "*OK*",        "👌", "ОК" },
		{ "*WASSUP*",    "🤨", "Что такое?" },
		{ "*SORRY*",     "🙏", "Извини" },
		{ "*BRAVO*",     "👏", "Браво" },
		{ "*ROFL*",      "🤣", "Смеюсь до слёз" },
		{ "*PARDON*",    "🙄", "Пардон" },
		{ "*NO*",        "🙅", "Нет" },
		{ "*CRAZY*",     "🤪", "Сумасшедший" },
		{ "*DONT_KNOW*", "🤷", "Не знаю" },
		{ "*DANCE*",     "💃", "Танцую" },
		{ "*YAHOO*",     "🙌", "Ура!" },
		{ "*HI*",        "👋", "Привет" },
		{ "*BYE*",       "👋", "Пока" },
		{ "*YES*",       "🤩", "Да!" },
		{ ";D",          "😆", "Хе-хе" },
		{ "*WALL*",      "🤦", "Об стену" },
		{ "*WRITE*",     "✍",  "Пишу" },
		{ "*SCRATCH*",   "🤔", "Задумался" },
	};
	return table;
}

const BuiltinMeta *findMetaForCodes(const QStringList &codes, int fallbackIndex) {
	const auto &table = builtinMetaTable();
	for (const QString &c : codes) {
		for (const auto &m : table) {
			if (c.compare(QLatin1String(m.primaryCode), Qt::CaseInsensitive) == 0) {
				return &m;
			}
		}
	}
	if (fallbackIndex >= 0 && fallbackIndex < table.size()) {
		return &table[fallbackIndex];
	}
	return nullptr;
}

bool startsWithUrlScheme(const QString &text, int pos) {
	const QStringView sv(text);
	const QStringView tail = sv.mid(pos);
	return tail.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive)
		|| tail.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)
		|| tail.startsWith(QStringLiteral("tg://"), Qt::CaseInsensitive);
}

bool matchTokenAt(const QString &text, int pos, const QString &pat) {
	if (pat.isEmpty() || pos + pat.size() > text.size()) {
		return false;
	}
	if (QStringView(text).mid(pos, pat.size()) != QStringView(pat)) {
		return false;
	}
	// Guard against breaking Windows paths ("C:\...") or URL schemes ("nostalgy://", "mailto:...").
	if (pat == QStringLiteral(":/") || pat == QStringLiteral(":\\")) {
		if (pos > 0 && text[pos - 1].isLetterOrNumber()) {
			return false;
		}
		if (pos + 2 < text.size() && (text[pos + 2] == QLatin1Char('/') || text[pos + 2] == QLatin1Char('\\'))) {
			return false;
		}
	}
	// Avoid matching alphanumeric/punctuation-only codes inside ordinary words like "2008)" or "ab:"
	const QChar first = pat[0];
	if (first.isLetterOrNumber() && pos > 0) {
		const QChar prev = text[pos - 1];
		if (prev.isLetterOrNumber() || prev == QLatin1Char('_')) {
			return false;
		}
	}
	return true;
}

} // namespace

SmileyManager::SmileyManager(QObject *parent)
: QObject(parent) {
	_animTimer.setInterval(50);
	connect(&_animTimer, &QTimer::timeout, this, &SmileyManager::onAnimTick);
}

QString SmileyManager::resourceUri(const QString &id) {
	return QStringLiteral("nostalgy-smiley://%1").arg(id);
}

QStringList SmileyManager::builtinFallbackCodes() {
	return {
		QStringLiteral(":-)"), QStringLiteral(":-D"), QStringLiteral(";-)"), QStringLiteral(":-("),
		QStringLiteral(":-P"), QStringLiteral("8-)"), QStringLiteral(":-O"), QStringLiteral(":-*"),
		QStringLiteral(">:-("), QStringLiteral(":-["), QStringLiteral("O:-)"), QStringLiteral("*THUMBS UP*"),
	};
}

void SmileyManager::clear() {
	_animTimer.stop();
	_packDir.clear();
	_entries.clear();
	_idToIndex.clear();
	_codeTokens.clear();
	_emojiTokens.clear();
	Q_EMIT packReloaded();
}

bool SmileyManager::loadFromDirectory(const QString &dirPath) {
	const QString clean = QDir::cleanPath(dirPath);
	_packDir = clean;
	_entries.clear();
	_idToIndex.clear();
	_codeTokens.clear();
	_emojiTokens.clear();

	if (clean.isEmpty() || !QDir(clean).exists()) {
		Q_EMIT packReloaded();
		return false;
	}

	const QString jsonPath = QDir(clean).filePath(QStringLiteral("pack.json"));
	const QString iniPath = QDir(clean).filePath(QStringLiteral("_define.ini"));
	if (QFile::exists(jsonPath)) {
		loadFromPackJson(clean, jsonPath);
	} else if (QFile::exists(iniPath)) {
		loadFromDefineIni(clean, iniPath);
	} else {
		// Auto-load any .gif files alphabetically with generated codes.
		QDir d(clean);
		const auto files = d.entryInfoList(
			{ QStringLiteral("*.gif"), QStringLiteral("*.png") },
			QDir::Files,
			QDir::Name);
		for (int i = 0; i < files.size(); ++i) {
			SmileyEntry e;
			e.id = files[i].completeBaseName();
			if (const auto *m = (i < builtinMetaTable().size()) ? &builtinMetaTable()[i] : nullptr) {
				e.primaryCode = QString::fromUtf8(m->primaryCode);
				e.codes = { e.primaryCode };
				e.unicodeEmoji = QString::fromUtf8(m->unicodeEmoji);
				e.title = QString::fromUtf8(m->titleRu);
			} else {
				e.primaryCode = QStringLiteral("*%1*").arg(e.id.toUpper());
				e.codes = { e.primaryCode };
				e.title = e.id;
			}
			loadGifEntry(e, files[i].absoluteFilePath());
			if (!e.frames.isEmpty()) {
				_idToIndex.insert(e.id, _entries.size());
				_entries.append(std::move(e));
			}
		}
	}

	rebuildMatchTables();
	Q_EMIT packReloaded();
	return !_entries.isEmpty();
}

void SmileyManager::loadFromDefineIni(const QString &dirPath, const QString &iniPath) {
	QFile f(iniPath);
	if (!f.open(QIODevice::ReadOnly)) return;
	const QByteArray raw = f.readAll();
	const QString text = QString::fromUtf8(raw);
	const QStringList lines = text.split(QRegularExpression(QStringLiteral("\\r?\\n")), Qt::KeepEmptyParts);

	QDir d(dirPath);
	const auto gifFiles = d.entryInfoList(
		{ QStringLiteral("*.gif"), QStringLiteral("*.png") },
		QDir::Files,
		QDir::Name);

	int lineIdx = 0;
	for (int fileIdx = 0; fileIdx < gifFiles.size(); ++fileIdx) {
		while (lineIdx < lines.size() && lines[lineIdx].trimmed().isEmpty()) {
			++lineIdx;
		}
		QStringList codes;
		if (lineIdx < lines.size()) {
			const QStringList parts = lines[lineIdx].split(QLatin1Char(','), Qt::SkipEmptyParts);
			for (const QString &rawPart : parts) {
				const QString trimmed = rawPart.trimmed();
				if (!trimmed.isEmpty() && !codes.contains(trimmed)) {
					codes.append(trimmed);
				}
			}
			++lineIdx;
		}

		SmileyEntry e;
		e.id = gifFiles[fileIdx].completeBaseName();
		if (codes.isEmpty()) {
			codes.append(QStringLiteral("*%1*").arg(e.id.toUpper()));
		}
		e.codes = codes;
		e.primaryCode = codes.first();
		if (const auto *meta = findMetaForCodes(codes, fileIdx)) {
			e.unicodeEmoji = QString::fromUtf8(meta->unicodeEmoji);
			e.title = QString::fromUtf8(meta->titleRu);
		} else {
			e.title = e.primaryCode;
		}

		loadGifEntry(e, gifFiles[fileIdx].absoluteFilePath());
		if (!e.frames.isEmpty()) {
			_idToIndex.insert(e.id, _entries.size());
			_entries.append(std::move(e));
		}
	}
}

void SmileyManager::loadFromPackJson(const QString &dirPath, const QString &jsonPath) {
	QFile f(jsonPath);
	if (!f.open(QIODevice::ReadOnly)) return;
	const auto doc = QJsonDocument::fromJson(f.readAll());
	if (!doc.isObject()) return;
	const QJsonArray arr = doc.object().value(QStringLiteral("smilies")).toArray();
	for (int i = 0; i < arr.size(); ++i) {
		const QJsonObject obj = arr[i].toObject();
		const QString file = obj.value(QStringLiteral("file")).toString();
		if (file.isEmpty()) continue;
		const QString fullPath = QDir(dirPath).filePath(file);
		if (!QFile::exists(fullPath)) continue;

		SmileyEntry e;
		e.id = obj.value(QStringLiteral("id")).toString(QFileInfo(fullPath).completeBaseName());
		e.title = obj.value(QStringLiteral("title")).toString();
		e.unicodeEmoji = obj.value(QStringLiteral("emoji")).toString();
		for (const auto &v : obj.value(QStringLiteral("codes")).toArray()) {
			const QString c = v.toString().trimmed();
			if (!c.isEmpty()) e.codes.append(c);
		}
		if (e.codes.isEmpty()) {
			e.codes.append(QStringLiteral("*%1*").arg(e.id.toUpper()));
		}
		e.primaryCode = e.codes.first();
		if (e.title.isEmpty()) {
			e.title = e.primaryCode;
		}
		loadGifEntry(e, fullPath);
		if (!e.frames.isEmpty()) {
			_idToIndex.insert(e.id, _entries.size());
			_entries.append(std::move(e));
		}
	}
}

void SmileyManager::loadGifEntry(SmileyEntry &entry, const QString &filePath) {
	QImageReader reader(filePath);
	reader.setAutoTransform(true);
	const int total = reader.imageCount();
	const int maxRead = (total > 0) ? total : 120;
	for (int fIdx = 0; fIdx < maxRead && reader.canRead(); ++fIdx) {
		QImage img = reader.read();
		if (img.isNull()) break;
		if (img.format() != QImage::Format_ARGB32_Premultiplied) {
			img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
		}
		int delay = reader.nextImageDelay();
		if (delay < 35) delay = 80;
		entry.frames.append({ img, delay });
		if (!entry.size.isValid()) {
			entry.size = img.size();
		}
	}
	if (!entry.size.isValid()) {
		entry.size = QSize(22, 22);
	}
}

void SmileyManager::rebuildMatchTables() {
	_codeTokens.clear();
	_emojiTokens.clear();
	QSet<QString> seenCodes;
	QSet<QString> seenEmojis;

	for (int i = 0; i < _entries.size(); ++i) {
		const auto &e = _entries[i];
		for (const QString &code : e.codes) {
			if (!code.isEmpty() && !seenCodes.contains(code)) {
				seenCodes.insert(code);
				_codeTokens.append({ code, i, false });
			}
		}
		if (!e.unicodeEmoji.isEmpty() && !seenEmojis.contains(e.unicodeEmoji)) {
			seenEmojis.insert(e.unicodeEmoji);
			_emojiTokens.append({ e.unicodeEmoji, i, true });
			// Also support emoji + U+FE0F variation selector variant.
			const QString vs = e.unicodeEmoji + QChar(0xFE0F);
			if (!seenEmojis.contains(vs)) {
				seenEmojis.insert(vs);
				_emojiTokens.append({ vs, i, true });
			}
		}
	}
	// Extra common Unicode synonyms that map nicely to standard Koloboks
	const auto addEmojiAlias = [&](const QString &emoji, const QString &primaryCode) {
		if (seenEmojis.contains(emoji)) return;
		for (int i = 0; i < _entries.size(); ++i) {
			if (_entries[i].primaryCode == primaryCode) {
				seenEmojis.insert(emoji);
				_emojiTokens.append({ emoji, i, true });
				const QString vs = emoji + QChar(0xFE0F);
				if (!seenEmojis.contains(vs)) {
					seenEmojis.insert(vs);
					_emojiTokens.append({ vs, i, true });
				}
				break;
			}
		}
	};
	addEmojiAlias(QStringLiteral("😀"), QStringLiteral(":-D"));
	addEmojiAlias(QStringLiteral("😃"), QStringLiteral(":-D"));
	addEmojiAlias(QStringLiteral("😁"), QStringLiteral(":-D"));
	addEmojiAlias(QStringLiteral("😂"), QStringLiteral("*ROFL*"));
	addEmojiAlias(QStringLiteral("🙂"), QStringLiteral(":-)"));
	addEmojiAlias(QStringLiteral("☹"), QStringLiteral(":-("));
	addEmojiAlias(QStringLiteral("😔"), QStringLiteral(":-("));
	addEmojiAlias(QStringLiteral("😭"), QStringLiteral(":'("));
	addEmojiAlias(QStringLiteral("❤"), QStringLiteral("*IN LOVE*"));
	addEmojiAlias(QStringLiteral("👍🏻"), QStringLiteral("*THUMBS UP*"));

	const auto byLongest = [](const MatchToken &a, const MatchToken &b) {
		return a.pattern.size() > b.pattern.size();
	};
	std::sort(_codeTokens.begin(), _codeTokens.end(), byLongest);
	std::sort(_emojiTokens.begin(), _emojiTokens.end(), byLongest);
}

const SmileyEntry *SmileyManager::entryById(const QString &id) const {
	const auto it = _idToIndex.constFind(id);
	if (it == _idToIndex.constEnd()) return nullptr;
	const int idx = it.value();
	return (idx >= 0 && idx < _entries.size()) ? &_entries[idx] : nullptr;
}

QImage SmileyManager::currentImage(const QString &id) const {
	const auto *e = entryById(id);
	if (!e || e->frames.isEmpty()) return QImage();
	const int idx = qBound(0, e->currentFrame, e->frames.size() - 1);
	return e->frames[idx].image;
}

void SmileyManager::registerResources(QTextDocument *doc, const QSet<QString> &usedIds) const {
	if (!doc || usedIds.isEmpty()) return;
	for (const QString &id : usedIds) {
		const QImage img = currentImage(id);
		if (!img.isNull()) {
			doc->addResource(QTextDocument::ImageResource, QUrl(resourceUri(id)), img);
		}
	}
}

QString SmileyManager::renderTextHtml(
		const QString &plainText,
		bool renderUnicodeAsKolobok,
		QSet<QString> *usedIdsOut) const {
	if (plainText.isEmpty()) return QString();
	if (_entries.isEmpty()) {
		return plainText.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br/>"));
	}

	QString out;
	out.reserve(plainText.size() * 2);
	int i = 0;
	const int n = plainText.size();

	while (i < n) {
		if (startsWithUrlScheme(plainText, i)) {
			int end = i;
			while (end < n && !plainText[end].isSpace()) {
				++end;
			}
			const QString rawUrl = plainText.mid(i, end - i);
			const QString escUrl = rawUrl.toHtmlEscaped();
			out += QStringLiteral("<a href='%1' style='color:#004080;'>%1</a>").arg(escUrl);
			i = end;
			continue;
		}

		int matchedEntry = -1;
		int matchedLen = 0;

		if (renderUnicodeAsKolobok) {
			for (const auto &tok : _emojiTokens) {
				if (i + tok.pattern.size() <= n
					&& QStringView(plainText).mid(i, tok.pattern.size()) == QStringView(tok.pattern)) {
					matchedEntry = tok.entryIndex;
					matchedLen = tok.pattern.size();
					break;
				}
			}
		}

		if (matchedEntry < 0) {
			for (const auto &tok : _codeTokens) {
				if (matchTokenAt(plainText, i, tok.pattern)) {
					matchedEntry = tok.entryIndex;
					matchedLen = tok.pattern.size();
					break;
				}
			}
		}

		if (matchedEntry >= 0 && matchedEntry < _entries.size()) {
			const auto &e = _entries[matchedEntry];
			if (usedIdsOut) {
				usedIdsOut->insert(e.id);
			}
			const int w = qBound(14, e.size.width(), 44);
			const int h = qBound(14, e.size.height(), 34);
			out += QStringLiteral("<img src='%1' width='%2' height='%3' style='vertical-align:middle;'/>")
				.arg(resourceUri(e.id))
				.arg(w)
				.arg(h);
			i += matchedLen;
			continue;
		}

		const QChar ch = plainText[i];
		if (ch == QLatin1Char('\n')) {
			out += QStringLiteral("<br/>");
		} else {
			out += QString(ch).toHtmlEscaped();
		}
		++i;
	}
	return out;
}

QString SmileyManager::convertCodesToUnicodeEmoji(const QString &plainText) const {
	if (plainText.isEmpty() || _codeTokens.isEmpty()) {
		return plainText;
	}
	QString out;
	out.reserve(plainText.size());
	int i = 0;
	const int n = plainText.size();
	while (i < n) {
		if (startsWithUrlScheme(plainText, i)) {
			int end = i;
			while (end < n && !plainText[end].isSpace()) ++end;
			out += plainText.mid(i, end - i);
			i = end;
			continue;
		}
		bool replaced = false;
		for (const auto &tok : _codeTokens) {
			if (matchTokenAt(plainText, i, tok.pattern)) {
				const auto &e = _entries[tok.entryIndex];
				if (!e.unicodeEmoji.isEmpty()) {
					out += e.unicodeEmoji;
					i += tok.pattern.size();
					replaced = true;
				}
				break;
			}
		}
		if (!replaced) {
			out += plainText[i];
			++i;
		}
	}
	return out;
}

void SmileyManager::acquireAnimator() {
	++_animatorRefs;
	if (_animatorRefs == 1 && !_entries.isEmpty()) {
		_tickClock.restart();
		_animTimer.start();
	}
}

void SmileyManager::releaseAnimator() {
	if (_animatorRefs > 0) {
		--_animatorRefs;
	}
	if (_animatorRefs == 0 && _animTimer.isActive()) {
		_animTimer.stop();
	}
}

void SmileyManager::onAnimTick() {
	if (_animatorRefs <= 0 || _entries.isEmpty()) {
		_animTimer.stop();
		return;
	}
	const int dt = qBound(20, static_cast<int>(_tickClock.restart()), 200);
	QSet<QString> changed;
	for (auto &e : _entries) {
		if (e.frames.size() <= 1) continue;
		e.accumMs += dt;
		const int delay = qMax(35, e.frames[e.currentFrame].delayMs);
		if (e.accumMs >= delay) {
			e.accumMs %= delay;
			e.currentFrame = (e.currentFrame + 1) % e.frames.size();
			changed.insert(e.id);
		}
	}
	if (!changed.isEmpty()) {
		Q_EMIT frameTick(changed);
	}
}

} // namespace Nostalgy
