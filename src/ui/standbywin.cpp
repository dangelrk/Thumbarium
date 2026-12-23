// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "standbywin.h"
#include "ui_standbywin.h"

StandByWin::StandByWin(QWidget *parent) :
	QDialog(parent),
	ui(new Ui::StandByWin)
{
	ui->setupUi(this);
	setWindowFlags(Qt::Tool | Qt::WindowStaysOnTopHint | Qt::CustomizeWindowHint);
	setWindowModality(Qt::ApplicationModal);
}

StandByWin::~StandByWin()
{
	delete ui;
}

void StandByWin::setStatusText(const QString &text)
{
	ui->labStatus->setText(text);
}
