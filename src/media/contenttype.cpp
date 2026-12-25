// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "contenttype.h"

#include <QCoreApplication>
#include <QIODevice>
#include <QSet>

#include <algorithm>

static const int ModuleHeader = 1084;
static const int SampleCount  = 31;

bool ContentType::isDoubtful(const QString &suffix)
{
	static const QSet<QString> suffixes = {"iff", "ilbm", "lbm", "ham", "ham8", "acbm", "anim", "8svx", "svx", "16sv", "maud", "mod"};
	return suffix.isEmpty() || suffixes.contains(suffix);
}

// Channels of a module, 0 if it is none
static int channels(const QByteArray &head)
{
	if(head.size() < ModuleHeader) return 0;

	const QByteArray mark = head.mid(1080, 4);
	const auto		 digit = [&mark](int i) { return ((mark.at(i) >= '0') && (mark.at(i) <= '9')) ? mark.at(i) - '0' : -1; };
	int				 result = 0;
	if((mark == "M.K.") || (mark == "M!K!") || (mark == "M&K!") || (mark == "N.T.") || (mark == "FLT4")) result = 4;
	else if((mark == "FLT8") || (mark == "OKTA") || (mark == "OCTA") || (mark == "CD81"))				 result = 8;
	else if(mark.endsWith("CHN") && (digit(0) > 0))														 result = digit(0);
	else if((mark.endsWith("CH") || mark.endsWith("CN")) && (digit(0) > 0) && (digit(1) >= 0))			 result = digit(0) * 10 + digit(1);
	const int length = static_cast<uchar>(head.at(950));
	return ((length >= 1) && (length <= 128)) ? result : 0;
}

bool ContentType::isModule(const QByteArray &head)
{
	return channels(head) > 0;
}

static FileType::Generic ofForm(const QByteArray &kind)
{
	static const QSet<QByteArray> pictures = {"ILBM", "PBM ", "ACBM", "DEEP", "RGB8", "RGBN"}, sounds = {"8SVX", "16SV", "MAUD", "AIFF", "AIFC"};

	if(kind == "ANIM")			return FileType::GT_VIDEO;
	if(pictures.contains(kind)) return FileType::GT_IMAGE;
	return sounds.contains(kind) ? FileType::GT_AUDIO : FileType::GT_UNKNOWN;
}

FileType::Generic ContentType::of(const QByteArray &head, const QString &suffix)
{
	if(head.startsWith("FORM")) return ofForm(head.mid(8, 4));
	if(isModule(head))			return FileType::GT_AUDIO;
	// what camcorders call .mod
	if(head.startsWith(QByteArray::fromHex("000001ba")) || head.startsWith(QByteArray::fromHex("000001b3"))) return FileType::GT_VIDEO;
	if(!suffix.isEmpty()) return FileType::GT_UNKNOWN;

	struct Mark {
		int				  at;
		QByteArray		  bytes;
		FileType::Generic type;
	};
	static const QList<Mark> marks = {
		{0, QByteArray::fromHex("ffd8ff"), FileType::GT_IMAGE}, {0, QByteArray::fromHex("89504e470d0a1a0a"), FileType::GT_IMAGE}, {0, "GIF8", FileType::GT_IMAGE}, {8, "WEBP", FileType::GT_IMAGE},
		{0, QByteArray("II*\0", 4), FileType::GT_IMAGE}, {0, QByteArray("MM\0*", 4), FileType::GT_IMAGE},
		{8, "AVI ", FileType::GT_VIDEO}, {0, QByteArray::fromHex("1a45dfa3"), FileType::GT_VIDEO}, {4, "ftyp", FileType::GT_VIDEO},
		{8, "WAVE", FileType::GT_AUDIO}, {0, "ID3", FileType::GT_AUDIO}, {0, "fLaC", FileType::GT_AUDIO}, {0, "OggS", FileType::GT_AUDIO},
		{0, "%PDF-", FileType::GT_DOCUMENT}, {0, "OTTO", FileType::GT_FONT}, {0, QByteArray::fromHex("0001000000"), FileType::GT_FONT}, {0, "ttcf", FileType::GT_FONT}, {0, "wOFF", FileType::GT_FONT},
	};
	for(const Mark &mark : marks) if(head.mid(mark.at, mark.bytes.size()) == mark.bytes) return ((mark.at != 8) || head.startsWith("RIFF")) ? mark.type : FileType::GT_UNKNOWN;
	return FileType::GT_UNKNOWN;
}

// Whatever was typed into the fields of a tracker
static QString typed(const QByteArray &field)
{
	const qsizetype end	 = field.indexOf('\0');
	QString			text = QString::fromLatin1((end < 0) ? field : field.left(end));

	for(QChar &c : text) if(!c.isPrint()) c = ' ';
	return text.trimmed();
}

void ContentType::readModule(QIODevice *device, MediaResult &result)
{
	device->seek(0);
	const QByteArray head = device->read(ModuleHeader);
	const int		 count = channels(head);
	if(count == 0) return;

	QStringList names;
	for(int i = 0; i < SampleCount; i++) names << typed(head.mid(20 + i * 30, 22));
	while(!names.isEmpty() && names.constLast().isEmpty()) names.removeLast();
	while(!names.isEmpty() && names.constFirst().isEmpty()) names.removeFirst();

	result.codec = "mod";
	result.title = typed(head.left(20));
	result.audio = QCoreApplication::translate("MediaReader", "%1 channels").arg(count);
	result.info	 = names.join('\n');
	result.ok	 = true;
}
