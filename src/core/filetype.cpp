// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "filetype.h"

#include <QCoreApplication>
#include <QHash>

static const QHash<int, QStringList> &lists()
{
	static const QHash<int, QStringList> map = [] {
		QHash<int, QStringList> res;
		const auto add = [&res](FileType::Generic type, const char *list) { res.insert(type, QString::fromLatin1(list).split(' ')); };

		add(FileType::GT_IMAGE, "jpg jpeg jpe jfif png gif bmp pbm pgm ppm xbm xpm tif tiff tga webp heic heif hif avif iff ilbm lbm ham ham8 acbm");
		add(FileType::GT_RAWIMAGE, "raw rw2 crw cr2 cr3 dng nef nrw arw sr2 srf orf raf pef rwl srw 3fr iiq erf mrw x3f fit fits fts");
		add(FileType::GT_VIDEO, "mkv avi mp4 m4v mov wmv asf mpg mpeg m2v vob ts m2ts mts webm flv f4v 3gp 3g2 ogv ogm divx rm rmvb dv mxf anim");
		add(FileType::GT_AUDIO, "mp3 flac wav ogg oga opus m4a aac wma aif aiff ape wv mka 8svx svx 16sv maud mod");
		add(FileType::GT_DOCUMENT, "pdf");
		add(FileType::GT_COMIC, "cbr cbz");
		// no source code and the like: there are too many of them, and nothing to see
		add(FileType::GT_TEXT, "txt md nfo log srt cue m3u m3u8 pls");
		add(FileType::GT_OFFICE, "docx xlsx pptx odt ods odp epub");
		add(FileType::GT_ARCHIVE, "zip tar");
		add(FileType::GT_FONT, "ttf otf ttc otc woff");

		return res;
	}();

	return map;
}

const QList<FileType::Generic> &FileType::groups()
{
	static const QList<Generic> list = {GT_IMAGE, GT_RAWIMAGE, GT_VIDEO, GT_AUDIO, GT_DOCUMENT, GT_COMIC, GT_OFFICE, GT_TEXT, GT_ARCHIVE, GT_FONT};

	return list;
}

const QStringList &FileType::suffixes(Generic group)
{
	static const QStringList none;
	const auto				 found = lists().constFind(group);

	return (found == lists().constEnd()) ? none : *found;
}

QString FileType::name(Generic group)
{
	switch(group) {
		case GT_IMAGE:	  return QCoreApplication::translate("FileType", "Photos");
		case GT_RAWIMAGE: return QCoreApplication::translate("FileType", "RAW photos");
		case GT_VIDEO:	  return QCoreApplication::translate("FileType", "Films");
		case GT_AUDIO:	  return QCoreApplication::translate("FileType", "Music");
		case GT_DOCUMENT: return QCoreApplication::translate("FileType", "PDF");
		case GT_COMIC:	  return QCoreApplication::translate("FileType", "Comics");
		case GT_TEXT:	  return QCoreApplication::translate("FileType", "Texts");
		case GT_OFFICE:	  return QCoreApplication::translate("FileType", "Office documents and e-books");
		case GT_ARCHIVE:  return QCoreApplication::translate("FileType", "Archives");
		case GT_FONT:	  return QCoreApplication::translate("FileType", "Fonts");
		case GT_UNKNOWN:  break;
	}
	return QString();
}

FileType::Generic FileType::fromSuffix(const QString &suffix)
{
	static const QHash<QString, Generic> map = [] {
		QHash<QString, Generic> res;
		for(Generic group : groups()) for(const QString &name : suffixes(group)) res.insert(name, group);
		return res;
	}();

	return map.value(suffix, GT_UNKNOWN);
}

QString FileType::suffix(const QString &filename)
{
	const qsizetype p	   = filename.lastIndexOf('.');
	const QString	result = (p == -1) ? QString() : filename.mid(p + 1).toLower();

	// The Amiga has it in front: "mod.intro". The others are source code.
	static const QSet<QString> code = {"rs", "js", "mjs", "jsx", "tsx", "py", "pyc", "c", "h", "cc", "cpp", "hpp", "css", "html", "htm", "json", "lua", "pl", "go", "d", "o", "xml", "yml", "yaml", "toml", "ini", "php", "java", "bak", "sh", "f90"};
	if((p == 3) && filename.startsWith("mod.", Qt::CaseInsensitive) && !result.isEmpty() && (fromSuffix(result) == GT_UNKNOWN) && !code.contains(result)) return "mod";
	return result;
}

FileType::Generic FileType::fromFileName(const QString &filename)
{
	return fromSuffix(suffix(filename));
}

// "jpg png * ?": a star for all others, a question mark for files without a suffix.
// Neither can be part of a suffix on Windows; elsewhere nobody uses it.
TypeSelection TypeSelection::fromText(const QString &text)
{
	TypeSelection	  result;
	const QStringList parts = text.toLower().split(' ', Qt::SkipEmptyParts);

	for(const QString &part : parts) {
		if(part == "*")		 result.mOthers = true;
		else if(part == "?") result.mUnnamed = true;
		else				 result.mSuffixes << part;
	}
	return result;
}

QString TypeSelection::toText() const
{
	QStringList parts = mSuffixes.values();

	parts.sort();
	if(mOthers)	 parts << "*";
	if(mUnnamed) parts << "?";
	return parts.join(' ');
}

TypeSelection TypeSelection::all()
{
	TypeSelection result;

	for(FileType::Generic group : FileType::groups()) result.add(group);
	result.mOthers = true;
	return result;
}

void TypeSelection::add(FileType::Generic group)
{
	for(const QString &suffix : FileType::suffixes(group)) mSuffixes << suffix;
}

bool TypeSelection::contains(const QString &filename) const
{
	const QString suffix = FileType::suffix(filename);

	if(suffix.isEmpty()) return mOthers || mUnnamed;
	return mSuffixes.contains(suffix) || (mOthers && (FileType::fromSuffix(suffix) == FileType::GT_UNKNOWN));
}

bool TypeSelection::reads(const QString &filename) const
{
	const QString suffix = FileType::suffix(filename);

	return suffix.isEmpty() ? mUnnamed : (mSuffixes.contains(suffix) && (FileType::fromSuffix(suffix) != FileType::GT_UNKNOWN));
}
