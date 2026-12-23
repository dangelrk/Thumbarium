// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#ifndef PROGRESSWIN_H
#define PROGRESSWIN_H

#include <QDialog>

class ScanOperation;

namespace Ui {
	class ProgressWin;
}

class ProgressWin : public QDialog
{
		Q_OBJECT

	public:
		explicit ProgressWin(QWidget *parent, ScanOperation *so);
		~ProgressWin();

		void setProgress1(int percent);
		void setProgress2(int percent);
		void setStatus1(const QString &status);
		void setStatus2(const QString &status);
		void setTitle(const QString &text);
		void enableCancelButton(bool state);

	private slots:
		void on_btnCancel_clicked();

	signals:
		void cancelOperation();

	private:
		Ui::ProgressWin *ui;
};

#endif // PROGRESSWIN_H
