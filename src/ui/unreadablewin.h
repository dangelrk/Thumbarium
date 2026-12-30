// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QDialog>
#include <QStringList>

#include "database.h"

class QLabel;
class QPushButton;
class QTreeWidget;

// Which files of a medium could not be read, and why. Stays open next to the main window;
// media that are done meanwhile are added.
class UnreadableWin : public QDialog
{
	Q_OBJECT

	public:
		struct File {
			QString folder;		// with the medium
			QString name;
			QString reason;
		};
		struct Files {
			QList<File> files;
			bool		more = false;		// than are shown
		};

		explicit UnreadableWin(QWidget *parent = nullptr);

		// All that the catalog knows of this medium, also from earlier. In any thread.
		static bool load(DataBase &db, DataBase::Id medium, Files &files);

		void clear();
		void add(DataBase::Id medium, const QString &name, const QString &token, const QStringList &folders);		// "folders": without access
		void setFiles(DataBase::Id medium, const Files &files, const QStringList &folders);
		bool	shows(DataBase::Id medium) const;
		QString token(DataBase::Id medium) const;
		void setFailed(DataBase::Id medium);		// the catalog could not be read

	signals:
		void seen(const QStringList &tokens);		// closed, after it had shown all of these media

	private:
		enum State {
			Loading,
			Loaded,
			Failed
		};
		struct Medium {
			DataBase::Id id = 0;
			QString		 name;
			QString		 token;
			QStringList	 folders;
			Files		 files;
			State		 state = Loading;
		};
		QList<Medium> mMedia;
		QLabel		 *mText;
		QTreeWidget	 *mList;
		QPushButton	 *mCopy;

		void fill();
		void copy();
};
