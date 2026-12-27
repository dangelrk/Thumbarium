// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "filmnaming.h"

#include <QCryptographicHash>

static const auto Options = QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption;

// Invalid if it is no pattern
static QRegularExpression compiled(const QString &pattern)
{
	static const QRegularExpression token("\\{([^{}]*)\\}");
	static const QRegularExpression blanks("[ ._]+");
	QString		result;
	QStringList known;
	qsizetype	last	= 0;
	const auto	literal = [&](const QString &text) {		// blanks are dots in some names
		QStringList parts = text.split(blanks);
		for(QString &part : parts) part = QRegularExpression::escape(part);
		return parts.join("[ ._]+");
	};

	for(auto it = token.globalMatch(pattern); it.hasNext();) {
		const QRegularExpressionMatch match = it.next();
		const QString				  name	= match.captured(1).trimmed().toLower();
		const QString				  part	= ((name == "title") || (name == "titel")) ? "title" : ((name == "year") || (name == "jahr")) ? "year" : (name == "rest") ? "rest" : QString();
		if(part.isEmpty() || known.contains(part)) return QRegularExpression("(");
		known << part;
		const QString before = literal(pattern.mid(last, match.capturedStart() - last));
		const qsizetype start = last;
		last = match.capturedEnd();
		if(part == "title")		result += before + "(?<title>.+?)";
		else if(part == "year") result += before + "(?<year>(?:19|20)\\d\\d)";
		// many names have nothing more to say
		else if(last == pattern.size()) {
			// "(1999)" ends with a bracket all the same, but " - " goes with the rest
			const QString text = pattern.mid(start, match.capturedStart() - start);
			qsizetype	  end  = text.size();
			while((end > 0) && QStringLiteral(" -\u2013_.,;+|~").contains(text.at(end - 1))) end--;
			result += literal(text.left(end)) + "(?:" + literal(text.mid(end)) + "(?<rest>.*))?";
		}
		else							result += before + "(?<rest>.*?)";
	}
	if(!known.contains("title")) return QRegularExpression("(");
	return QRegularExpression("^" + result + literal(pattern.mid(last)) + "$", Options);
}

FilmNaming::FilmNaming(const QStringList &patterns, const QStringList &words)
{
	for(const QString &line : patterns) {
		const QString pattern = line.simplified().normalized(QString::NormalizationForm_C);
		if(pattern.isEmpty() || mPatterns.contains(pattern)) continue;
		const QRegularExpression expression = compiled(pattern);
		if(!expression.isValid()) continue;
		mPatterns << pattern;
		mCompiled << expression;
	}
	QStringList escaped;
	for(const QString &line : words) {
		const QString word = line.simplified().normalized(QString::NormalizationForm_C);
		if(word.isEmpty() || mWords.contains(word, Qt::CaseInsensitive)) continue;
		mWords << word;
		escaped << QRegularExpression::escape(word).replace("\\ ", "[ ._-]+");
	}
	if(!escaped.isEmpty()) mWordPattern = QRegularExpression("(?<![\\p{L}\\p{N}])(?:" + escaped.join('|') + ")(?![\\p{L}\\p{N}])", Options);
}

int FilmNaming::number() const
{
	if(isEmpty()) return 0;
	const QByteArray hash = QCryptographicHash::hash((mPatterns.join('\n') + '\t' + mWords.join('\n')).toUtf8(), QCryptographicHash::Sha1);
	return 1 + ((static_cast<uchar>(hash.at(0)) << 12) | (static_cast<uchar>(hash.at(1)) << 4) | (static_cast<uchar>(hash.at(2)) >> 4));
}

bool FilmNaming::match(const QString &name, Parts &parts) const
{
	for(const QRegularExpression &pattern : mCompiled) {
		const QRegularExpressionMatch match = pattern.match(name);
		if(!match.hasMatch() || match.captured("title").trimmed().isEmpty()) continue;
		parts.title	  = match.captured("title").trimmed();
		parts.hasRest = pattern.namedCaptureGroups().contains("rest");
		parts.rest	  = parts.hasRest ? match.captured("rest").trimmed() : QString();
		parts.year	  = pattern.namedCaptureGroups().contains("year") ? match.captured("year").toInt() : 0;
		return true;
	}
	return false;
}

int FilmNaming::wrong(const QStringList &patterns)
{
	for(qsizetype i = 0; i < patterns.size(); i++) if(!patterns.at(i).trimmed().isEmpty() && !compiled(patterns.at(i).simplified()).isValid()) return static_cast<int>(i);
	return -1;
}
