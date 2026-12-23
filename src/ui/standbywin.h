// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#ifndef STANDBYWIN_H
#define STANDBYWIN_H

#include <QDialog>

namespace Ui {
	class StandByWin;
}

class StandByWin : public QDialog
{
		Q_OBJECT

	public:
		explicit StandByWin(QWidget *parent = 0);
		~StandByWin();

		void setStatusText(const QString &text);

	private:
		Ui::StandByWin *ui;
};

#endif // STANDBYWIN_H
