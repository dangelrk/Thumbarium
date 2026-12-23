// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#ifndef MAINWIN_H
#define MAINWIN_H

#include <QMainWindow>

#include "database.h"
#include "browserview.h"

namespace Ui {
	class MainWin;
}

class MainWin : public QMainWindow
{
		Q_OBJECT

	public:
		explicit MainWin(QWidget *parent = 0);
		~MainWin();

		void show();

	private slots:
		void on_btnOptions_clicked();

		void on_btnOpenCatalog_clicked();

		void on_btnNew_clicked();

		void on_btnAddMedia_clicked();

		void on_btnImport_clicked();

	private:
		Ui::MainWin *ui;
		BrowserView	*mBrowserView;
		QString		 mDBName;
		DataBase	*mDB;

		bool useCatalog(const QString &fileName, bool create);

		void enableButtons();
		void disableButtons();

};

#endif // MAINWIN_H
