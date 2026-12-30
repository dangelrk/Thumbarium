// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "sealedtext.h"

#include "database.h"

static const QString Mark = "sealed:";

static QByteArray &currentKey()
{
	static QByteArray key;

	return key;
}

void SealedText::use(const DataBase *db)
{
	Cipher::wipe(currentKey());
	if(db != nullptr) currentKey() = db->settingsKey();
}

QString SealedText::seal(const QString &text)
{
	if(currentKey().isEmpty()) return text;
	return Mark + QString::fromLatin1(Cipher::sealWith(currentKey(), text.toUtf8(), "settings").toBase64());
}

QString SealedText::open(const QString &stored)
{
	if(!stored.startsWith(Mark)) return stored;
	if(currentKey().isEmpty())	 return QString();
	return QString::fromUtf8(Cipher::openWith(currentKey(), QByteArray::fromBase64(stored.mid(Mark.size()).toLatin1()), "settings").value_or(QByteArray()));
}
