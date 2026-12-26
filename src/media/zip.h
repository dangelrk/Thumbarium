// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "mediareader.h"

// The directory at the end of a ZIP file, and single files out of it
class Zip
{
	public:
		struct File {
			QString name;
			quint64 packed	 = 0;
			quint64 unpacked = 0;
			quint64 offset	 = 0;
			quint16 method	 = 0;
			bool	locked	 = false;		// with a password
		};
		static constexpr quint64 Start = 256 * 1024;		// title and author are there

		explicit Zip(QIODevice *device) : mDevice(device) {}

		bool			   open(const StopFunction &stop);
		const QList<File> &files() const { return mFiles; }		// without folders
		// only the start of a large one
		QByteArray		   content(const QString &name);
		QByteArray		   content(const File &file, quint64 limit = Start);

	private:
		QIODevice  *mDevice;
		QList<File> mFiles;
		quint64		mShift = 0;		// may wrap around

		QByteArray readAt(quint64 offset, quint64 size);
};
