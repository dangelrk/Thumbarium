// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#ifndef SCANWIN_H
#define SCANWIN_H

#include "database.h"

#include <QDialog>
#include <QString>

namespace Ui {
	class ScanWin;
}

class ScanWin : public QDialog
{
		Q_OBJECT

	public:
		explicit ScanWin(QWidget *parent, DataBase *db);
		~ScanWin();

	private slots:
		void on_btnScan_clicked();

		void on_btnCancel_clicked();

		void on_btnBasePath_clicked();

		void on_edtBasePath_editingFinished();

		void on_edtMediaName_textEdited(const QString &arg1);

	private:
		DataBase	*mDB;
		Ui::ScanWin *ui;
		QString		 mDirName;
		QString		 mMediaName;

		void enableScanButton();

};

#endif // SCANWIN_H
