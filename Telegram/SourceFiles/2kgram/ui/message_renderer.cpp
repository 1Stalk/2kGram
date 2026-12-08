#include "2kgram/ui/message_renderer.h"

#include "2kgram/model/shell_backend.h"
#include "2kgram/packs/smiley_manager.h"
#include "2kgram/ui/proxy_confirm_dialog.h"
#include "2kgram/ui/theme.h"

#include <QtCore/QBuffer>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtGui/QClipboard>
#include <QtGui/QDesktopServices>
#include <QtGui/QGuiApplication>
#include <QtGui/QLinearGradient>
#include <QtGui/QPainter>
#include <QtGui/QPolygon>
#include <QtGui/QTextBlock>
#include <QtGui/QTextCursor>
#include <QtGui/QTextDocument>
#include <algorithm>

namespace Gram2k::MessageRenderer {
namespace {

QString pixmapDataUri(Theme::IconId id, int size = 14) {
	const QPixmap pm = Theme::iconPixmap(id, size);
	QByteArray bytes;
	QBuffer buf(&bytes);
	buf.open(QIODevice::WriteOnly);
	pm.save(&buf, "PNG");
	return QStringLiteral("data:image/png;base64,%1").arg(QString::fromLatin1(bytes.toBase64()));
}

// Draws a lightweight QIP-styled placeholder of exact pre-reserved dimensions
// before even an inline thumbnail arrives, preventing any vertical layout shift.
QImage makePlaceholderThumb(const QSize &size, AttachmentKind kind) {
	const int w = qMax(48, size.width());
	const int h = qMax(48, size.height());
	QImage img(w, h, QImage::Format_ARGB32);
	QPainter p(&img);
	QLinearGradient grad(0, 0, w, h);
	grad.setColorAt(0.0, QColor(0xDE, 0xEC, 0xFA));
	grad.setColorAt(1.0, QColor(0xC4, 0xDC, 0xF4));
	p.fillRect(img.rect(), grad);

	p.setPen(QColor(0x88, 0xA8, 0xC8));
	p.drawRect(img.rect().adjusted(0, 0, -1, -1));

	if (kind == AttachmentKind::Video) {
		p.setRenderHint(QPainter::Antialiasing, true);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(0x1E, 0x4A, 0x7A, 150));
		p.drawEllipse(QPoint(w / 2, h / 2), 14, 14);
		p.setBrush(Qt::white);
		QPolygon tri;
		tri << QPoint(w / 2 - 4, h / 2 - 6)
			<< QPoint(w / 2 - 4, h / 2 + 6)
			<< QPoint(w / 2 + 7, h / 2);
		p.drawPolygon(tri);
	} else {
		p.setPen(QColor(0x3A, 0x62, 0x8A));
		p.setFont(Theme::uiFont(7, false));
		p.drawText(img.rect(), Qt::AlignCenter, QStringLiteral("Загрузка..."));
	}
	return img;
}

bool isValidFenceLanguage(const QString &lang) {
	if (lang.isEmpty() || lang.size() > 32) {
		return false;
	}
	for (const QChar ch : lang) {
		const ushort u = ch.unicode();
		const bool ok = (u >= 'a' && u <= 'z')
			|| (u >= 'A' && u <= 'Z')
			|| (u >= '0' && u <= '9')
			|| u == '-' || u == '+' || u == '#' || u == '_' || u == '.';
		if (!ok) {
			return false;
		}
	}
	return true;
}

bool isWordBoundaryBefore(const QString &s, int pos) {
	if (pos <= 0) return true;
	const QChar prev = s.at(pos - 1);
	return !prev.isLetterOrNumber() && prev != QLatin1Char('_');
}

bool isWordBoundaryAfter(const QString &s, int pos) {
	if (pos >= s.size()) return true;
	const QChar next = s.at(pos);
	return !next.isLetterOrNumber() && next != QLatin1Char('_');
}

bool isAllowedLinkScheme(const QString &url) {
	return url.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive)
		|| url.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive)
		|| url.startsWith(QStringLiteral("tg://"), Qt::CaseInsensitive)
		|| url.startsWith(QStringLiteral("mailto:"), Qt::CaseInsensitive);
}

// Recursively parses inline markdown inside a plain (non-Pre) text chunk and appends
// cleaned characters + relative entities to `out`.
void parseInlineChunk(const QString &src, ParsedMarkdown &out) {
	const int n = src.size();
	int i = 0;

	auto tryDelim = [&](const QString &delim, TextEntityKind kind, bool singleLine) -> bool {
		const int dlen = delim.size();
		if (i + dlen * 2 >= n || src.mid(i, dlen) != delim) {
			return false;
		}
		if (!isWordBoundaryBefore(src, i)) {
			return false;
		}
		// Reject delimiter immediately followed by same delimiter char or whitespace-only
		if (src.at(i + dlen) == delim.at(0)) {
			return false;
		}
		int closePos = -1;
		for (int j = i + dlen; j + dlen <= n; ++j) {
			if (singleLine && src.at(j) == QLatin1Char('\n')) {
				break;
			}
			if (src.mid(j, dlen) == delim && isWordBoundaryAfter(src, j + dlen)) {
				if (j > i + dlen) {
					closePos = j;
					break;
				}
			}
		}
		if (closePos < 0) {
			return false;
		}
		const QString inner = src.mid(i + dlen, closePos - (i + dlen));
		if (inner.trimmed().isEmpty()) {
			return false;
		}
		const int startOff = out.text.size();
		if (kind == TextEntityKind::Code) {
			out.text.append(inner);
		} else {
			parseInlineChunk(inner, out);
		}
		const int endOff = out.text.size();
		if (endOff > startOff) {
			out.entities.append(MessageEntity{ kind, startOff, endOff - startOff, QString() });
		}
		i = closePos + dlen;
		return true;
	};

	while (i < n) {
		const QChar ch = src.at(i);

		// 1. Inline code: `code` (single-line, verbatim)
		if (ch == QLatin1Char('`')) {
			int closePos = -1;
			for (int j = i + 1; j < n; ++j) {
				if (src.at(j) == QLatin1Char('\n')) {
					break;
				}
				if (src.at(j) == QLatin1Char('`')) {
					if (j > i + 1) {
						closePos = j;
					}
					break;
				}
			}
			if (closePos > i + 1) {
				const QString inner = src.mid(i + 1, closePos - (i + 1));
				const int startOff = static_cast<int>(out.text.size());
				out.text.append(inner);
				out.entities.append(MessageEntity{
					TextEntityKind::Code,
					startOff,
					static_cast<int>(inner.size()),
					QString()
				});
				i = closePos + 1;
				continue;
			}
		}

		// 2. Markdown link: [label](url)
		if (ch == QLatin1Char('[')) {
			const int rb = src.indexOf(QLatin1Char(']'), i + 1);
			if (rb > i + 1 && rb + 1 < n && src.at(rb + 1) == QLatin1Char('(')) {
				const int rp = src.indexOf(QLatin1Char(')'), rb + 2);
				if (rp > rb + 2) {
					const QString label = src.mid(i + 1, rb - (i + 1));
					const QString url = src.mid(rb + 2, rp - (rb + 2)).trimmed();
					if (!label.contains(QLatin1Char('\n'))
						&& !url.contains(QLatin1Char('\n'))
						&& isAllowedLinkScheme(url)) {
						const int startOff = static_cast<int>(out.text.size());
						out.text.append(label);
						out.entities.append(MessageEntity{
							TextEntityKind::CustomUrl,
							startOff,
							static_cast<int>(label.size()),
							url
						});
						i = rp + 1;
						continue;
					}
				}
			}
		}

		// 3. Telegram inline styles: **bold**, __italic__, ~~strike~~, ||spoiler||
		if (ch == QLatin1Char('*') && tryDelim(QStringLiteral("**"), TextEntityKind::Bold, false)) continue;
		if (ch == QLatin1Char('_') && tryDelim(QStringLiteral("__"), TextEntityKind::Italic, false)) continue;
		if (ch == QLatin1Char('~') && tryDelim(QStringLiteral("~~"), TextEntityKind::StrikeOut, false)) continue;
		if (ch == QLatin1Char('|') && tryDelim(QStringLiteral("||"), TextEntityKind::Spoiler, false)) continue;

		out.text.append(ch);
		++i;
	}
}

// Parses non-Pre text with line-level blockquotes (> quote) and inline markdown.
void parsePlainSegmentWithQuotes(const QString &seg, ParsedMarkdown &out) {
	if (seg.isEmpty()) return;
	const QStringList lines = seg.split(QLatin1Char('\n'));
	int idx = 0;
	while (idx < lines.size()) {
		if (lines.at(idx).startsWith(QStringLiteral("> "))) {
			const int quoteStart = out.text.size();
			QStringList quoteLines;
			while (idx < lines.size() && lines.at(idx).startsWith(QStringLiteral("> "))) {
				quoteLines.append(lines.at(idx).mid(2));
				++idx;
			}
			parseInlineChunk(quoteLines.join(QLatin1Char('\n')), out);
			const int quoteEnd = out.text.size();
			if (quoteEnd > quoteStart) {
				out.entities.append(MessageEntity{
					TextEntityKind::Blockquote,
					quoteStart,
					quoteEnd - quoteStart,
					QString()
				});
			}
			if (idx < lines.size()) {
				out.text.append(QLatin1Char('\n'));
			}
		} else {
			parseInlineChunk(lines.at(idx), out);
			++idx;
			if (idx < lines.size()) {
				out.text.append(QLatin1Char('\n'));
			}
		}
	}
}

// ===== Lightweight Syntax Highlighter (QIP Light Theme Palette) =====
enum class SyntaxFamily {
	Plain,
	Shell,
	CLike,
	Python,
	JsonYaml,
	Markup,
	Sql,
};

SyntaxFamily classifyLanguage(const QString &langRaw) {
	const QString l = langRaw.trimmed().toLower();
	if (l.isEmpty() || l == QStringLiteral("text") || l == QStringLiteral("txt")
		|| l == QStringLiteral("plain") || l == QStringLiteral("plaintext")) {
		return SyntaxFamily::Plain;
	}
	if (l == QStringLiteral("shell") || l == QStringLiteral("sh") || l == QStringLiteral("bash")
		|| l == QStringLiteral("zsh") || l == QStringLiteral("cmd") || l == QStringLiteral("bat")
		|| l == QStringLiteral("batch") || l == QStringLiteral("powershell")
		|| l == QStringLiteral("ps1") || l == QStringLiteral("ps")
		|| l == QStringLiteral("console") || l == QStringLiteral("terminal")) {
		return SyntaxFamily::Shell;
	}
	if (l == QStringLiteral("python") || l == QStringLiteral("py")) {
		return SyntaxFamily::Python;
	}
	if (l == QStringLiteral("json") || l == QStringLiteral("yaml")
		|| l == QStringLiteral("yml") || l == QStringLiteral("toml")
		|| l == QStringLiteral("ini")) {
		return SyntaxFamily::JsonYaml;
	}
	if (l == QStringLiteral("html") || l == QStringLiteral("xml")
		|| l == QStringLiteral("svg") || l == QStringLiteral("css")) {
		return SyntaxFamily::Markup;
	}
	if (l == QStringLiteral("sql") || l == QStringLiteral("sqlite")
		|| l == QStringLiteral("postgres") || l == QStringLiteral("mysql")) {
		return SyntaxFamily::Sql;
	}
	if (l == QStringLiteral("c") || l == QStringLiteral("cpp") || l == QStringLiteral("c++")
		|| l == QStringLiteral("cc") || l == QStringLiteral("cxx") || l == QStringLiteral("h")
		|| l == QStringLiteral("hpp") || l == QStringLiteral("cs") || l == QStringLiteral("csharp")
		|| l == QStringLiteral("c#") || l == QStringLiteral("java") || l == QStringLiteral("js")
		|| l == QStringLiteral("javascript") || l == QStringLiteral("ts")
		|| l == QStringLiteral("typescript") || l == QStringLiteral("jsx")
		|| l == QStringLiteral("tsx") || l == QStringLiteral("go") || l == QStringLiteral("golang")
		|| l == QStringLiteral("rust") || l == QStringLiteral("rs") || l == QStringLiteral("swift")
		|| l == QStringLiteral("kotlin") || l == QStringLiteral("kt") || l == QStringLiteral("php")) {
		return SyntaxFamily::CLike;
	}
	return SyntaxFamily::Plain;
}

const QSet<QString> &shellKeywords() {
	static const QSet<QString> s = {
		QStringLiteral("cd"), QStringLiteral("dir"), QStringLiteral("ls"), QStringLiteral("pwd"),
		QStringLiteral("echo"), QStringLiteral("cat"), QStringLiteral("type"), QStringLiteral("mkdir"),
		QStringLiteral("rmdir"), QStringLiteral("rm"), QStringLiteral("del"), QStringLiteral("cp"),
		QStringLiteral("copy"), QStringLiteral("mv"), QStringLiteral("move"), QStringLiteral("cls"),
		QStringLiteral("clear"), QStringLiteral("exit"), QStringLiteral("set"), QStringLiteral("export"),
		QStringLiteral("unset"), QStringLiteral("sudo"), QStringLiteral("su"), QStringLiteral("chmod"),
		QStringLiteral("chown"), QStringLiteral("grep"), QStringLiteral("find"), QStringLiteral("sed"),
		QStringLiteral("awk"), QStringLiteral("curl"), QStringLiteral("wget"), QStringLiteral("ssh"),
		QStringLiteral("scp"), QStringLiteral("tar"), QStringLiteral("zip"), QStringLiteral("unzip"),
		QStringLiteral("git"), QStringLiteral("cmake"), QStringLiteral("ninja"), QStringLiteral("make"),
		QStringLiteral("python"), QStringLiteral("python3"), QStringLiteral("pip"), QStringLiteral("node"),
		QStringLiteral("npm"), QStringLiteral("npx"), QStringLiteral("cargo"), QStringLiteral("docker"),
		QStringLiteral("if"), QStringLiteral("then"), QStringLiteral("else"), QStringLiteral("fi"),
		QStringLiteral("for"), QStringLiteral("in"), QStringLiteral("do"), QStringLiteral("done"),
		QStringLiteral("while"), QStringLiteral("function"), QStringLiteral("return"), QStringLiteral("call"),
	};
	return s;
}

const QSet<QString> &cLikeKeywords() {
	static const QSet<QString> s = {
		QStringLiteral("auto"), QStringLiteral("bool"), QStringLiteral("break"), QStringLiteral("case"),
		QStringLiteral("catch"), QStringLiteral("char"), QStringLiteral("class"), QStringLiteral("const"),
		QStringLiteral("constexpr"), QStringLiteral("continue"), QStringLiteral("default"), QStringLiteral("delete"),
		QStringLiteral("do"), QStringLiteral("double"), QStringLiteral("else"), QStringLiteral("enum"),
		QStringLiteral("explicit"), QStringLiteral("export"), QStringLiteral("false"), QStringLiteral("final"),
		QStringLiteral("float"), QStringLiteral("fn"), QStringLiteral("for"), QStringLiteral("func"),
		QStringLiteral("function"), QStringLiteral("if"), QStringLiteral("impl"), QStringLiteral("import"),
		QStringLiteral("in"), QStringLiteral("inline"), QStringLiteral("int"), QStringLiteral("interface"),
		QStringLiteral("let"), QStringLiteral("long"), QStringLiteral("match"), QStringLiteral("mut"),
		QStringLiteral("namespace"), QStringLiteral("new"), QStringLiteral("null"), QStringLiteral("nullptr"),
		QStringLiteral("override"), QStringLiteral("package"), QStringLiteral("private"), QStringLiteral("protected"),
		QStringLiteral("pub"), QStringLiteral("public"), QStringLiteral("return"), QStringLiteral("self"),
		QStringLiteral("short"), QStringLiteral("static"), QStringLiteral("struct"), QStringLiteral("switch"),
		QStringLiteral("template"), QStringLiteral("this"), QStringLiteral("throw"), QStringLiteral("true"),
		QStringLiteral("try"), QStringLiteral("type"), QStringLiteral("typedef"), QStringLiteral("typename"),
		QStringLiteral("unsigned"), QStringLiteral("use"), QStringLiteral("using"), QStringLiteral("var"),
		QStringLiteral("virtual"), QStringLiteral("void"), QStringLiteral("while"), QStringLiteral("async"),
		QStringLiteral("await"), QStringLiteral("from"),
	};
	return s;
}

const QSet<QString> &pythonKeywords() {
	static const QSet<QString> s = {
		QStringLiteral("and"), QStringLiteral("as"), QStringLiteral("assert"), QStringLiteral("async"),
		QStringLiteral("await"), QStringLiteral("break"), QStringLiteral("class"), QStringLiteral("continue"),
		QStringLiteral("def"), QStringLiteral("del"), QStringLiteral("elif"), QStringLiteral("else"),
		QStringLiteral("except"), QStringLiteral("False"), QStringLiteral("finally"), QStringLiteral("for"),
		QStringLiteral("from"), QStringLiteral("global"), QStringLiteral("if"), QStringLiteral("import"),
		QStringLiteral("in"), QStringLiteral("is"), QStringLiteral("lambda"), QStringLiteral("None"),
		QStringLiteral("nonlocal"), QStringLiteral("not"), QStringLiteral("or"), QStringLiteral("pass"),
		QStringLiteral("raise"), QStringLiteral("return"), QStringLiteral("True"), QStringLiteral("try"),
		QStringLiteral("while"), QStringLiteral("with"), QStringLiteral("yield"), QStringLiteral("print"),
		QStringLiteral("self"),
	};
	return s;
}

const QSet<QString> &sqlKeywords() {
	static const QSet<QString> s = {
		QStringLiteral("select"), QStringLiteral("from"), QStringLiteral("where"), QStringLiteral("insert"),
		QStringLiteral("into"), QStringLiteral("values"), QStringLiteral("update"), QStringLiteral("set"),
		QStringLiteral("delete"), QStringLiteral("create"), QStringLiteral("table"), QStringLiteral("drop"),
		QStringLiteral("alter"), QStringLiteral("join"), QStringLiteral("left"), QStringLiteral("right"),
		QStringLiteral("inner"), QStringLiteral("outer"), QStringLiteral("on"), QStringLiteral("group"),
		QStringLiteral("order"), QStringLiteral("by"), QStringLiteral("limit"), QStringLiteral("as"),
		QStringLiteral("and"), QStringLiteral("or"), QStringLiteral("not"), QStringLiteral("null"),
		QStringLiteral("primary"), QStringLiteral("key"), QStringLiteral("distinct"), QStringLiteral("having"),
	};
	return s;
}

QString spanColor(const QString &raw, const char *hexColor, bool bold = false, bool italic = false) {
	QString style = QStringLiteral("color:%1;").arg(QLatin1String(hexColor));
	if (bold) style += QStringLiteral(" font-weight:bold;");
	if (italic) style += QStringLiteral(" font-style:italic;");
	return QStringLiteral("<span style='%1'>%2</span>").arg(style, raw.toHtmlEscaped());
}

QString highlightCodeHtml(const QString &code, const QString &language) {
	const SyntaxFamily fam = classifyLanguage(language);
	if (fam == SyntaxFamily::Plain) {
		return code.toHtmlEscaped();
	}

	QString out;
	out.reserve(code.size() * 2);
	const int n = code.size();
	int i = 0;

	while (i < n) {
		const QChar ch = code.at(i);

		// Line comments: # (Shell, Python, JsonYaml) or // (CLike) or -- (Sql)
		if ((fam == SyntaxFamily::Shell || fam == SyntaxFamily::Python || fam == SyntaxFamily::JsonYaml)
			&& ch == QLatin1Char('#')) {
			int end = code.indexOf(QLatin1Char('\n'), i);
			if (end < 0) end = n;
			out += spanColor(code.mid(i, end - i), "#6A7B8C", false, true);
			i = end;
			continue;
		}
		if (fam == SyntaxFamily::CLike && i + 1 < n && ch == QLatin1Char('/') && code.at(i + 1) == QLatin1Char('/')) {
			int end = code.indexOf(QLatin1Char('\n'), i);
			if (end < 0) end = n;
			out += spanColor(code.mid(i, end - i), "#6A7B8C", false, true);
			i = end;
			continue;
		}
		if (fam == SyntaxFamily::CLike && i + 1 < n && ch == QLatin1Char('/') && code.at(i + 1) == QLatin1Char('*')) {
			int end = code.indexOf(QStringLiteral("*/"), i + 2);
			end = (end < 0) ? n : (end + 2);
			out += spanColor(code.mid(i, end - i), "#6A7B8C", false, true);
			i = end;
			continue;
		}
		if (fam == SyntaxFamily::Sql && i + 1 < n && ch == QLatin1Char('-') && code.at(i + 1) == QLatin1Char('-')) {
			int end = code.indexOf(QLatin1Char('\n'), i);
			if (end < 0) end = n;
			out += spanColor(code.mid(i, end - i), "#6A7B8C", false, true);
			i = end;
			continue;
		}
		// Preprocessor directives in C-like (#include, #define)
		if (fam == SyntaxFamily::CLike && ch == QLatin1Char('#')
			&& (i == 0 || code.at(i - 1) == QLatin1Char('\n'))) {
			int j = i + 1;
			while (j < n && (code.at(j).isLetter() || code.at(j) == QLatin1Char('_'))) ++j;
			out += spanColor(code.mid(i, j - i), "#7A1FA2", true);
			i = j;
			continue;
		}

		// Markup tags: <tag ...>
		if (fam == SyntaxFamily::Markup && ch == QLatin1Char('<')) {
			int j = i + 1;
			if (j < n && code.at(j) == QLatin1Char('/')) ++j;
			while (j < n && (code.at(j).isLetterOrNumber() || code.at(j) == QLatin1Char('-') || code.at(j) == QLatin1Char(':'))) ++j;
			if (j > i + 1) {
				out += spanColor(code.mid(i, j - i), "#0044AA", true);
				i = j;
				continue;
			}
		}

		// Quoted strings: "..." or '...'
		if (ch == QLatin1Char('"') || ch == QLatin1Char('\'')) {
			const QChar quote = ch;
			int j = i + 1;
			while (j < n && code.at(j) != QLatin1Char('\n')) {
				if (code.at(j) == QLatin1Char('\\') && j + 1 < n) {
					j += 2;
					continue;
				}
				if (code.at(j) == quote) {
					++j;
					break;
				}
				++j;
			}
			const QString tok = code.mid(i, j - i);
			// In JSON, keys before ':' get blue highlight
			if (fam == SyntaxFamily::JsonYaml && quote == QLatin1Char('"')) {
				int k = j;
				while (k < n && (code.at(k) == QLatin1Char(' ') || code.at(k) == QLatin1Char('\t'))) ++k;
				if (k < n && code.at(k) == QLatin1Char(':')) {
					out += spanColor(tok, "#0044AA", true);
					i = j;
					continue;
				}
			}
			out += spanColor(tok, "#007020");
			i = j;
			continue;
		}

		// Shell variables ($VAR, ${VAR}, %VAR%) and CLI flags (-x, --flag)
		if (fam == SyntaxFamily::Shell) {
			if (ch == QLatin1Char('$')) {
				int j = i + 1;
				if (j < n && code.at(j) == QLatin1Char('{')) {
					const int close = code.indexOf(QLatin1Char('}'), j + 1);
					j = (close > j) ? (close + 1) : (j + 1);
				} else {
					while (j < n && (code.at(j).isLetterOrNumber() || code.at(j) == QLatin1Char('_'))) ++j;
				}
				if (j > i + 1) {
					out += spanColor(code.mid(i, j - i), "#7A1FA2");
					i = j;
					continue;
				}
			}
			if (ch == QLatin1Char('%') && i + 2 < n) {
				int j = i + 1;
				while (j < n && (code.at(j).isLetterOrNumber() || code.at(j) == QLatin1Char('_'))) ++j;
				if (j > i + 1 && j < n && code.at(j) == QLatin1Char('%')) {
					out += spanColor(code.mid(i, j + 1 - i), "#7A1FA2");
					i = j + 1;
					continue;
				}
			}
			if (ch == QLatin1Char('-') && (i == 0 || code.at(i - 1).isSpace())
				&& i + 1 < n && (code.at(i + 1).isLetter() || code.at(i + 1) == QLatin1Char('-'))) {
				int j = i + 1;
				while (j < n && (code.at(j).isLetterOrNumber() || code.at(j) == QLatin1Char('-') || code.at(j) == QLatin1Char('_'))) ++j;
				out += spanColor(code.mid(i, j - i), "#9A4A00");
				i = j;
				continue;
			}
		}

		// Numbers
		if (ch.isDigit() && (i == 0 || (!code.at(i - 1).isLetterOrNumber() && code.at(i - 1) != QLatin1Char('_')))) {
			int j = i;
			if (ch == QLatin1Char('0') && j + 1 < n && (code.at(j + 1) == QLatin1Char('x') || code.at(j + 1) == QLatin1Char('X'))) {
				j += 2;
				while (j < n && (code.at(j).isDigit() || (code.at(j).toLower() >= QLatin1Char('a') && code.at(j).toLower() <= QLatin1Char('f')))) ++j;
			} else {
				while (j < n && (code.at(j).isDigit() || code.at(j) == QLatin1Char('.'))) ++j;
			}
			out += spanColor(code.mid(i, j - i), "#9A4A00");
			i = j;
			continue;
		}

		// Identifiers / Keywords
		if (ch.isLetter() || ch == QLatin1Char('_')) {
			int j = i + 1;
			while (j < n && (code.at(j).isLetterOrNumber() || code.at(j) == QLatin1Char('_'))) ++j;
			const QString word = code.mid(i, j - i);
			bool isKw = false;
			if (fam == SyntaxFamily::Shell) {
				// Highlight command keywords at start of line or after pipes/chains/spaces
				const bool atCmdPos = (i == 0) || code.at(i - 1) == QLatin1Char('\n')
					|| code.at(i - 1) == QLatin1Char(' ') || code.at(i - 1) == QLatin1Char('\t')
					|| code.at(i - 1) == QLatin1Char(';') || code.at(i - 1) == QLatin1Char('|')
					|| code.at(i - 1) == QLatin1Char('&');
				isKw = atCmdPos && shellKeywords().contains(word.toLower());
			} else if (fam == SyntaxFamily::CLike) {
				isKw = cLikeKeywords().contains(word);
			} else if (fam == SyntaxFamily::Python) {
				isKw = pythonKeywords().contains(word);
			} else if (fam == SyntaxFamily::Sql) {
				isKw = sqlKeywords().contains(word.toLower());
			} else if (fam == SyntaxFamily::JsonYaml) {
				isKw = (word == QStringLiteral("true") || word == QStringLiteral("false") || word == QStringLiteral("null"));
			}
			if (isKw) {
				out += spanColor(word, "#0044AA", true);
			} else {
				out += word.toHtmlEscaped();
			}
			i = j;
			continue;
		}

		out += QString(ch).toHtmlEscaped();
		++i;
	}
	return out;
}

QString renderPlainRunHtml(
		const QString &run,
		const SmileyManager *smilies,
		bool renderUnicodeAsKolobok,
		QSet<QString> *msgSmileyIds,
		bool allowSmilies) {
	if (run.isEmpty()) return QString();
	if (allowSmilies && smilies && smilies->hasPack()) {
		return smilies->renderTextHtml(run, renderUnicodeAsKolobok, msgSmileyIds);
	}
	return run.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br/>"));
}

struct IndexedEntity {
	int index = -1; // original index inside MessageItem::entities
	TextEntityKind kind = TextEntityKind::Code;
	int start = 0;
	int end = 0;
	QString data;
};

QString renderInlineSegmentHtml(
		const MessageItem &msg,
		int segStart,
		int segEnd,
		const QVector<IndexedEntity> &entities,
		const SmileyManager *smilies,
		bool renderUnicodeAsKolobok,
		QSet<QString> *msgSmileyIds) {
	if (segStart >= segEnd) return QString();

	// Collect all cut boundaries strictly inside [segStart, segEnd]
	QVector<int> cuts;
	cuts.append(segStart);
	cuts.append(segEnd);
	for (const auto &e : entities) {
		if (e.kind == TextEntityKind::Pre || e.kind == TextEntityKind::Blockquote) {
			continue;
		}
		if (e.end <= segStart || e.start >= segEnd) {
			continue;
		}
		const int s = qMax(segStart, e.start);
		const int t = qMin(segEnd, e.end);
		cuts.append(s);
		cuts.append(t);
	}
	std::sort(cuts.begin(), cuts.end());
	cuts.erase(std::unique(cuts.begin(), cuts.end()), cuts.end());

	QString html;
	for (int ci = 0; ci + 1 < cuts.size(); ++ci) {
		const int a = cuts.at(ci);
		const int b = cuts.at(ci + 1);
		if (a >= b) continue;

		bool isBold = false;
		bool isItalic = false;
		bool isUnderline = false;
		bool isStrike = false;
		bool isSpoiler = false;
		int codeEntityIdx = -1;
		QString linkUrl;

		for (const auto &e : entities) {
			if (e.kind == TextEntityKind::Pre || e.kind == TextEntityKind::Blockquote) {
				continue;
			}
			if (e.start <= a && e.end >= b) {
				switch (e.kind) {
				case TextEntityKind::Bold: isBold = true; break;
				case TextEntityKind::Italic: isItalic = true; break;
				case TextEntityKind::Underline: isUnderline = true; break;
				case TextEntityKind::StrikeOut: isStrike = true; break;
				case TextEntityKind::Spoiler: isSpoiler = true; break;
				case TextEntityKind::Code:
					if (codeEntityIdx < 0) codeEntityIdx = e.index;
					break;
				case TextEntityKind::CustomUrl:
					if (!e.data.isEmpty()) linkUrl = e.data;
					break;
				case TextEntityKind::Url:
					if (linkUrl.isEmpty()) {
						linkUrl = msg.text.mid(e.start, e.end - e.start);
						if (!linkUrl.contains(QStringLiteral("://"))) {
							linkUrl.prepend(QStringLiteral("https://"));
						}
					}
					break;
				default:
					break;
				}
			}
		}

		const QString sub = msg.text.mid(a, b - a);
		if (codeEntityIdx >= 0) {
			// Inline monospace code: click-to-copy, raw monospace, no smiley replacement.
			QString escaped = sub.toHtmlEscaped();
			escaped.replace(QStringLiteral("  "), QStringLiteral(" &nbsp;"));
			escaped.replace(QLatin1Char('\n'), QStringLiteral("<br/>"));
			const QString href = QStringLiteral("gram2k://copy/%1/%2").arg(msg.id).arg(codeEntityIdx);
			html += QStringLiteral(
				"<a href='%1' style='text-decoration:none; color:#103A68; background-color:#E2EEF9; "
				"font-family:Consolas,\"Courier New\",monospace; font-size:8.5pt;'>&nbsp;%2&nbsp;</a>")
				.arg(href, escaped);
			continue;
		}

		const bool allowSmilies = linkUrl.isEmpty();
		QString piece = renderPlainRunHtml(sub, smilies, renderUnicodeAsKolobok, msgSmileyIds, allowSmilies);

		if (isBold) piece = QStringLiteral("<b>%1</b>").arg(piece);
		if (isItalic) piece = QStringLiteral("<i>%1</i>").arg(piece);
		if (isUnderline) piece = QStringLiteral("<u>%1</u>").arg(piece);
		if (isStrike) piece = QStringLiteral("<s>%1</s>").arg(piece);
		if (isSpoiler) {
			piece = QStringLiteral("<span style='background-color:#C6D3E2; color:#5A6B7E;'>%1</span>").arg(piece);
		}
		if (!linkUrl.isEmpty()) {
			piece = QStringLiteral("<a href='%1' style='color:#0040A0; text-decoration:underline;'>%2</a>")
				.arg(linkUrl.toHtmlEscaped(), piece);
		}
		html += piece;
	}
	return html;
}

QString renderPreBlockHtml(const MessageItem &msg, const IndexedEntity &ent) {
	const QString rawCode = msg.text.mid(ent.start, ent.end - ent.start);
	const QString langLabel = ent.data.trimmed().isEmpty()
		? QStringLiteral("код")
		: ent.data.trimmed();
	const QString copyHref = QStringLiteral("gram2k://copy/%1/%2").arg(msg.id).arg(ent.index);
	const QString highlighted = highlightCodeHtml(rawCode, ent.data);

	return QStringLiteral(
		"<table width='100%' cellspacing='0' cellpadding='0' "
		"style='margin-top:3px; margin-bottom:3px; border-collapse:collapse; border:1px solid #9EB8D8; background-color:#F4F8FD;'>"
		"<tr style='background-color:#DCE8F5;'>"
		"<td style='background-color:#DCE8F5; border-bottom:1px solid #B6CBE2; padding:2px 6px; "
		"font-family:Tahoma,sans-serif; font-size:7.5pt; color:#2C4C70;'><b>%1</b></td>"
		"<td align='right' style='background-color:#DCE8F5; border-bottom:1px solid #B6CBE2; padding:2px 6px; "
		"font-family:Tahoma,sans-serif; font-size:7.5pt;'>"
		"<a href='%2' style='color:#004080; text-decoration:none; font-weight:bold;'>[Копировать]</a>"
		"</td>"
		"</tr>"
		"<tr>"
		"<td colspan='2' style='background-color:#F4F8FD; padding:5px 7px;'>"
		"<pre style='margin:0; white-space:pre-wrap; font-family:Consolas,\"Courier New\",monospace; "
		"font-size:8.5pt; color:#162436;'>%3</pre>"
		"</td>"
		"</tr>"
		"</table>")
		.arg(langLabel.toHtmlEscaped(), copyHref, highlighted);
}

QString renderFormattedBodyHtml(
		QTextDocument *doc,
		const MessageItem &msg,
		const SmileyManager *smilies,
		bool renderUnicodeAsKolobok,
		QSet<QString> *usedSmileyIdsOut) {
	if (msg.text.isEmpty()) {
		return QString();
	}

	QSet<QString> msgSmileyIds;
	const int textLen = msg.text.size();

	// Fast path: plain text with no entities
	if (msg.entities.isEmpty()) {
		QString html = renderPlainRunHtml(msg.text, smilies, renderUnicodeAsKolobok, &msgSmileyIds, true);
		if (!msgSmileyIds.isEmpty() && smilies) {
			smilies->registerResources(doc, msgSmileyIds);
			if (usedSmileyIdsOut) usedSmileyIdsOut->unite(msgSmileyIds);
		}
		const QString textStyle = msg.isDeleted
			? QStringLiteral(" style='color:#666666; text-decoration:line-through;'")
			: QStringLiteral(" style='color:#000000;'");
		return QStringLiteral("<div style='margin-top:1px;'><span%1>%2</span></div>").arg(textStyle, html);
	}

	// Sanitize & index entities (preserve original index for gram2k://copy/<msgId>/<idx>)
	QVector<IndexedEntity> entities;
	entities.reserve(msg.entities.size());
	for (int idx = 0; idx < msg.entities.size(); ++idx) {
		const auto &e = msg.entities.at(idx);
		const int s = qBound(0, e.offset, textLen);
		const int t = qBound(s, e.offset + e.length, textLen);
		if (t <= s) continue;
		entities.append(IndexedEntity{ idx, e.kind, s, t, e.data });
	}

	// Collect top-level non-overlapping block entities (Pre, Blockquote)
	QVector<IndexedEntity> blocks;
	for (const auto &e : entities) {
		if (e.kind == TextEntityKind::Pre || e.kind == TextEntityKind::Blockquote) {
			blocks.append(e);
		}
	}
	std::sort(blocks.begin(), blocks.end(), [](const IndexedEntity &a, const IndexedEntity &b) {
		if (a.start != b.start) return a.start < b.start;
		return (a.end - a.start) > (b.end - b.start);
	});

	QVector<IndexedEntity> topBlocks;
	int lastBlockEnd = 0;
	for (const auto &b : blocks) {
		if (b.start >= lastBlockEnd) {
			topBlocks.append(b);
			lastBlockEnd = b.end;
		}
	}

	const QString textStyle = msg.isDeleted
		? QStringLiteral(" style='color:#666666; text-decoration:line-through;'")
		: QStringLiteral(" style='color:#000000;'");

	QString outHtml;
	int cursor = 0;

	auto flushInline = [&](int from, int to, bool trimLeadingNl, bool trimTrailingNl) {
		if (trimLeadingNl && from < to && msg.text.at(from) == QLatin1Char('\n')) {
			++from;
		}
		if (trimTrailingNl && from < to && msg.text.at(to - 1) == QLatin1Char('\n')) {
			--to;
		}
		if (from >= to) return;
		const QString inner = renderInlineSegmentHtml(
			msg, from, to, entities, smilies, renderUnicodeAsKolobok, &msgSmileyIds);
		if (!inner.isEmpty()) {
			outHtml += QStringLiteral("<div style='margin-top:1px;'><span%1>%2</span></div>")
				.arg(textStyle, inner);
		}
	};

	for (const auto &blk : topBlocks) {
		flushInline(cursor, blk.start, cursor > 0, true);
		if (blk.kind == TextEntityKind::Pre) {
			outHtml += renderPreBlockHtml(msg, blk);
		} else if (blk.kind == TextEntityKind::Blockquote) {
			const QString inner = renderInlineSegmentHtml(
				msg, blk.start, blk.end, entities, smilies, renderUnicodeAsKolobok, &msgSmileyIds);
			outHtml += QStringLiteral(
				"<table cellspacing='0' cellpadding='3' "
				"style='margin-top:2px; margin-bottom:2px; background-color:#EDF5FF; border-left:2px solid #357EC9;'>"
				"<tr><td style='color:#1A304A;'>%1</td></tr>"
				"</table>")
				.arg(inner);
		}
		cursor = blk.end;
	}
	flushInline(cursor, textLen, cursor > 0, false);

	if (!msgSmileyIds.isEmpty() && smilies) {
		smilies->registerResources(doc, msgSmileyIds);
		if (usedSmileyIdsOut) usedSmileyIdsOut->unite(msgSmileyIds);
	}
	return outHtml;
}

} // namespace

ParsedMarkdown parseMarkdown(const QString &input) {
	ParsedMarkdown out;
	if (input.isEmpty()) {
		return out;
	}

	QString norm = input;
	norm.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
	norm.replace(QLatin1Char('\r'), QLatin1Char('\n'));

	const int n = norm.size();
	int i = 0;
	int plainStart = 0;

	while (i < n) {
		if (i + 3 <= n && norm.mid(i, 3) == QStringLiteral("```")) {
			const int closePos = norm.indexOf(QStringLiteral("```"), i + 3);
			if (closePos >= i + 3) {
				// Flush text before this fenced block
				if (i > plainStart) {
					parsePlainSegmentWithQuotes(norm.mid(plainStart, i - plainStart), out);
				}

				const QString raw = norm.mid(i + 3, closePos - (i + 3));
				QString lang;
				QString codeBody = raw;
				const int nlPos = raw.indexOf(QLatin1Char('\n'));
				if (nlPos >= 0) {
					const QString firstLine = raw.left(nlPos).trimmed();
					if (firstLine.isEmpty()) {
						codeBody = raw.mid(nlPos + 1);
					} else if (isValidFenceLanguage(firstLine)) {
						lang = firstLine;
						codeBody = raw.mid(nlPos + 1);
					}
				}
				if (codeBody.endsWith(QLatin1Char('\n'))) {
					codeBody.chop(1);
				}

				if (!codeBody.isEmpty()) {
					if (!out.text.isEmpty() && !out.text.endsWith(QLatin1Char('\n'))) {
						out.text.append(QLatin1Char('\n'));
					}
					const int startOff = static_cast<int>(out.text.size());
					out.text.append(codeBody);
					out.entities.append(MessageEntity{
						TextEntityKind::Pre,
						startOff,
						static_cast<int>(codeBody.size()),
						lang
					});
					// Ensure newline separator if non-newline content follows
					const int afterFence = closePos + 3;
					if (afterFence < n && norm.at(afterFence) != QLatin1Char('\n')) {
						out.text.append(QLatin1Char('\n'));
					}
				}

				i = closePos + 3;
				plainStart = i;
				continue;
			}
		}
		++i;
	}

	if (plainStart < n) {
		parsePlainSegmentWithQuotes(norm.mid(plainStart), out);
	}

	return out;
}

QString transformOutsideCode(
		const QString &input,
		const std::function<QString(const QString &)> &transformFn) {
	if (input.isEmpty() || !transformFn) {
		return input;
	}
	QString out;
	out.reserve(input.size());
	const int n = input.size();
	int i = 0;
	int plainStart = 0;

	while (i < n) {
		if (i + 3 <= n && input.mid(i, 3) == QStringLiteral("```")) {
			const int closePos = input.indexOf(QStringLiteral("```"), i + 3);
			if (closePos >= i + 3) {
				if (i > plainStart) {
					out += transformFn(input.mid(plainStart, i - plainStart));
				}
				out += input.mid(i, closePos + 3 - i);
				i = closePos + 3;
				plainStart = i;
				continue;
			}
		}
		if (input.at(i) == QLatin1Char('`')) {
			int closePos = -1;
			for (int j = i + 1; j < n; ++j) {
				if (input.at(j) == QLatin1Char('\n') || input.at(j) == QLatin1Char('\r')) {
					break;
				}
				if (input.at(j) == QLatin1Char('`')) {
					if (j > i + 1) closePos = j;
					break;
				}
			}
			if (closePos > i + 1) {
				if (i > plainStart) {
					out += transformFn(input.mid(plainStart, i - plainStart));
				}
				out += input.mid(i, closePos + 1 - i);
				i = closePos + 1;
				plainStart = i;
				continue;
			}
		}
		++i;
	}
	if (plainStart < n) {
		out += transformFn(input.mid(plainStart));
	}
	return out;
}

QString renderMessageHtml(
		QTextDocument *doc,
		const MessageItem &msg,
		bool withDivider,
		bool highlighted,
		const SmileyManager *smilies,
		bool renderUnicodeAsKolobok,
		QSet<QString> *usedSmileyIdsOut) {
	static const QString inIcon = pixmapDataUri(Theme::IconId::IncomingMessage, 14);
	static const QString outIcon = pixmapDataUri(Theme::IconId::OutgoingMessage, 14);

	const QString hdrColor = msg.outgoing ? QStringLiteral("#0000FF") : QStringLiteral("#FF0000");
	const QString iconUri = msg.outgoing ? outIcon : inIcon;
	const QString timeStr = msg.timestamp.toString(QStringLiteral("HH:mm:ss d/MM/yyyy"));

	QString tags;
	if (msg.isEdited) {
		tags += QStringLiteral(" <span style='color:#666666; font-weight:normal;'>[edited]</span>");
	}
	if (msg.isDeleted) {
		tags += QStringLiteral(" <span style='color:#A80000; font-weight:normal;'>[deleted]</span>");
	}

	QString replyHtml;
	if (!msg.replySender.isEmpty() || !msg.replyPreview.isEmpty()) {
		const QString quoteBody = msg.isQuote
			? QStringLiteral("«%1»").arg(msg.replyPreview.toHtmlEscaped())
			: msg.replyPreview.toHtmlEscaped();
		const QString prefix = msg.replySender.isEmpty()
			? QString()
			: QStringLiteral("<b>%1</b>: ").arg(msg.replySender.toHtmlEscaped());
		replyHtml = QStringLiteral(
			"<table cellspacing='0' cellpadding='2' style='margin-top:2px; margin-bottom:2px; margin-left:2px; background:%1; border-left:2px solid #357EC9;'>"
			"<tr><td style='font-size:7.5pt; color:#004080;'>%2<span style='color:#303030;%3'>%4</span></td></tr>"
			"</table>")
			.arg(
				msg.isQuote ? QStringLiteral("#E6F2FF") : QStringLiteral("#EDF5FF"),
				prefix,
				msg.isQuote ? QStringLiteral(" font-style:italic;") : QString(),
				quoteBody);
	}

	QString attachHtml;
	if (msg.attachmentKind != AttachmentKind::None) {
		QString kindTag;
		QString bg = QStringLiteral("#EEF4FC");
		QString linkHref = QStringLiteral("gram2k://media/%1").arg(msg.id);
		QString linkColor = QStringLiteral("#004080");
		switch (msg.attachmentKind) {
		case AttachmentKind::Photo:
			kindTag = QStringLiteral("[Фото]");
			bg = QStringLiteral("#EBF5FF");
			break;
		case AttachmentKind::Video:
			kindTag = QStringLiteral("▶ [Видео]");
			bg = QStringLiteral("#EBF2FF");
			break;
		case AttachmentKind::File:
			kindTag = QStringLiteral("[Файл]");
			bg = QStringLiteral("#F4F6FA");
			break;
		case AttachmentKind::Voice:
			kindTag = msg.isVoicePlaying
				? QStringLiteral("|| [Пауза]")
				: QStringLiteral("▶ [Слушать]");
			bg = msg.isVoicePlaying
				? QStringLiteral("#E2F5DE")
				: QStringLiteral("#F0F8EE");
			linkHref = QStringLiteral("gram2k://voice/%1").arg(msg.id);
			linkColor = QStringLiteral("#005A20");
			break;
		case AttachmentKind::Sticker:
			kindTag = QStringLiteral("[Стикер]");
			bg = QStringLiteral("#FFFBE8");
			break;
		case AttachmentKind::None:
			break;
		}

		QString metaText = msg.attachmentMeta;
		if (msg.attachmentKind == AttachmentKind::Voice && !msg.voiceProgressText.isEmpty()) {
			metaText = msg.voiceProgressText;
		}
		const QString metaStr = metaText.isEmpty()
			? QString()
			: QStringLiteral(" <span style='color:#555555;'>(%1)</span>").arg(metaText.toHtmlEscaped());

		QString thumbBlock;
		const bool wantsThumb = !msg.thumbnail.isNull() || msg.thumbnailSize.isValid();
		if (wantsThumb && doc) {
			const QSize displaySz = msg.thumbnailSize.isValid()
				? msg.thumbnailSize
				: msg.thumbnail.size();
			QImage thumbToShow = !msg.thumbnail.isNull()
				? msg.thumbnail
				: makePlaceholderThumb(displaySz, msg.attachmentKind);
			if (thumbToShow.size() != displaySz && displaySz.isValid()) {
				thumbToShow = thumbToShow.scaled(displaySz, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
			}

			const QString thumbUri = QStringLiteral("gram2k-thumb://%1").arg(msg.id);
			doc->addResource(QTextDocument::ImageResource, QUrl(thumbUri), thumbToShow);
			thumbBlock = QStringLiteral(
				"<div style='margin-bottom:2px;'>"
				"<a href='%1'><img src='%2' width='%3' height='%4'/></a>"
				"</div>")
				.arg(linkHref, thumbUri)
				.arg(displaySz.width())
				.arg(displaySz.height());
		}

		attachHtml = QStringLiteral(
			"<table cellspacing='0' cellpadding='3' style='margin-top:2px; margin-bottom:2px; background:%1; border:1px solid #B0C8E0;'>"
			"<tr><td style='font-size:8pt; color:%2;'>"
			"%3"
			"<div><a href='%4' style='color:%2; text-decoration:none;'><b>%5</b> %6</a>%7</div>"
			"</td></tr>"
			"</table>")
			.arg(bg, linkColor, thumbBlock, linkHref, kindTag, msg.attachmentTitle.toHtmlEscaped(), metaStr);
	}

	QString reactHtml;
	if (!msg.reactions.isEmpty()) {
		QStringList pills;
		for (const auto &rb : msg.reactions) {
			const QString pillBg = rb.chosen ? QStringLiteral("#D2E8FF") : QStringLiteral("#F0F4F8");
			const QString pillBorder = rb.chosen ? QStringLiteral("#357EC9") : QStringLiteral("#B8C8D8");
			pills.append(QStringLiteral(
				"<span style='background:%1; border:1px solid %2; padding:0px 4px; font-size:7.5pt; color:#004080;'>%3 %4</span>")
				.arg(pillBg, pillBorder, rb.emoji.toHtmlEscaped()).arg(rb.count));
		}
		reactHtml = QStringLiteral("<div style='margin-top:2px;'>%1</div>").arg(pills.join(QStringLiteral(" &nbsp;")));
	}

	const QString escapedSender = msg.senderName.toHtmlEscaped();
	const QString bodyHtml = renderFormattedBodyHtml(doc, msg, smilies, renderUnicodeAsKolobok, usedSmileyIdsOut);

	QString wrapperStyle = withDivider
		? QStringLiteral("margin-bottom:6px; padding-bottom:4px; border-bottom:1px solid #E2ECF8;")
		: QStringLiteral("margin-bottom:5px;");
	if (highlighted) {
		wrapperStyle += QStringLiteral(" background:#FFF6D6; border:1px solid #D8B860; padding:2px 4px;");
	}

	// Embed <a name='msg_<id>'></a> anchor so ChatPaneWidget can locate any message
	// for Go-to-Message navigation and exact Quote & Reply attribution.
	// Note: never place <br/> right before a <table> in Qt RichText, or QTextDocument inserts an empty line.
	return QStringLiteral(
		"<div style='%1'>"
		"<div style='margin:0;'><a name='msg_%2'><img src='%3' width='14' height='14' style='vertical-align:middle;'/></a> "
		"<span style='color:%4; font-weight:bold;'>%5 (%6)</span>%7</div>"
		"%8%9%10%11"
		"</div>")
		.arg(wrapperStyle)
		.arg(msg.id)
		.arg(iconUri, hdrColor, escapedSender, timeStr, tags, replyHtml, bodyHtml, attachHtml, reactHtml);
}

bool updateVoiceLabelInPlace(
		QTextDocument *doc,
		MessageKey msgId,
		const QString &title,
		const QString &meta,
		bool playing,
		const QString &progressText) {
	if (!doc || msgId == 0) return false;
	const QString targetHref = QStringLiteral("gram2k://voice/%1").arg(msgId);
	for (QTextBlock block = doc->begin(); block.isValid(); block = block.next()) {
		bool found = false;
		for (auto it = block.begin(); !it.atEnd(); ++it) {
			const QTextFragment frag = it.fragment();
			if (frag.isValid() && frag.charFormat().anchorHref() == targetHref) {
				found = true;
				break;
			}
		}
		if (!found) continue;

		const QString kindTag = playing
			? QStringLiteral("|| [Пауза]")
			: QStringLiteral("▶ [Слушать]");
		const QString displayMeta = !progressText.isEmpty() ? progressText : meta;
		const QString metaStr = displayMeta.isEmpty()
			? QString()
			: QStringLiteral(" <span style='color:#555555;'>(%1)</span>").arg(displayMeta.toHtmlEscaped());
		const QString label = title.isEmpty() ? QStringLiteral("Голосовое сообщение") : title;
		const QString html = QStringLiteral(
			"<a href='%1' style='color:#005A20; text-decoration:none;'><b>%2</b> %3</a>%4")
			.arg(targetHref, kindTag, label.toHtmlEscaped(), metaStr);

		QTextCursor c(block);
		c.setPosition(block.position());
		c.setPosition(block.position() + qMax(0, block.length() - 1), QTextCursor::KeepAnchor);
		c.insertHtml(html);
		return true;
	}
	return false;
}

QString resolveCopySnippet(const QUrl &url, const QHash<MessageKey, MessageItem> &messages) {
	if (url.scheme() != QStringLiteral("gram2k") || url.host() != QStringLiteral("copy")) {
		return QString();
	}
	const QStringList parts = url.path().split(QLatin1Char('/'), Qt::SkipEmptyParts);
	if (parts.size() != 2) {
		return QString();
	}
	bool okMsg = false;
	bool okEnt = false;
	const MessageKey msgId = parts.at(0).toLongLong(&okMsg);
	const int entIdx = parts.at(1).toInt(&okEnt);
	if (!okMsg || !okEnt || msgId == 0 || entIdx < 0) {
		return QString();
	}
	const auto it = messages.constFind(msgId);
	if (it == messages.constEnd() || entIdx >= it->entities.size()) {
		return QString();
	}
	const auto &ent = it->entities.at(entIdx);
	const int start = qBound(0, ent.offset, it->text.size());
	const int len = qBound(0, ent.length, it->text.size() - start);
	return it->text.mid(start, len);
}

void handleAnchorClick(
		const QUrl &url,
		IShellBackend *backend,
		const ChatKey &chat,
		const QHash<MessageKey, MessageItem> *messages,
		const std::function<void(const QString &)> &onCopied) {
	if (url.scheme() == QStringLiteral("gram2k")) {
		const QString host = url.host();
		if (host == QStringLiteral("copy")) {
			if (messages) {
				const QString snippet = resolveCopySnippet(url, *messages);
				if (!snippet.isEmpty()) {
					if (auto *cb = QGuiApplication::clipboard()) {
						cb->setText(snippet);
					}
					if (onCopied) {
						onCopied(snippet);
					}
				}
			}
			return;
		}
		if (!backend) return;
		const QString idStr = url.path().mid(1);
		bool ok = false;
		const MessageKey msgId = idStr.toLongLong(&ok);
		if (!ok || msgId == 0) return;
		if (host == QStringLiteral("media")) {
			backend->openMedia(chat, msgId);
		} else if (host == QStringLiteral("voice")) {
			backend->toggleVoicePlayback(chat, msgId);
		}
		return;
	}
	if (url.scheme() == QStringLiteral("http")
		|| url.scheme() == QStringLiteral("https")
		|| url.scheme() == QStringLiteral("tg")) {
		if (backend && ProxyConfirmDialog::isProxyUrl(url.toString())) {
			backend->openProxyLink(url.toString());
			return;
		}
		QDesktopServices::openUrl(url);
	}
}

} // namespace Gram2k::MessageRenderer
