// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "filmnaming.h"

#include <QDialog>

class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;
class QTimer;

// How films are named in this catalog, tried out with some of them
class NamingWin final : public QDialog
{
	Q_OBJECT

	public:
		explicit NamingWin(const FilmNaming &naming, QWidget *parent = nullptr);

		void	   setNames(const QStringList &names);		// of files in the catalog
		FilmNaming naming() const;

	private:
		QPlainTextEdit *mPatterns;
		QPlainTextEdit *mWords;
		QTableWidget   *mTable;
		QLabel		   *mResult;
		QPushButton	   *mOk;
		QTimer		   *mTimer;
		QStringList		mNames;

		void refresh();
};
