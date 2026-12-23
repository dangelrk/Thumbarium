// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "progresswin.h"
#include "ui_progresswin.h"

#include <QDebug>

#include "scanmedia.h"
#include "scanoperation.h"

ProgressWin::ProgressWin(QWidget *parent, ScanOperation *so) :
	QDialog(parent),
	ui(new Ui::ProgressWin)
{
	ui->setupUi(this);
	setWindowFlags(Qt::Tool | Qt::WindowStaysOnTopHint | Qt::CustomizeWindowHint);

	connect(this, SIGNAL(cancelOperation()), so, SLOT(cancelOperation()));
}

ProgressWin::~ProgressWin()
{
	delete ui;
}

void ProgressWin::on_btnCancel_clicked()
{
qDebug() << "cancel pressed";
	emit cancelOperation();
}

void ProgressWin::setProgress1(int percent)
{
	ui->progressBar1->setValue(percent);
}

void ProgressWin::setProgress2(int percent)
{
	ui->progressBar2->setValue(percent);
}

void ProgressWin::setStatus1(const QString &status)
{
	ui->labStatus1->setText(status);
}

void ProgressWin::setStatus2(const QString &status)
{
	ui->labStatus2->setText(status);
}

void ProgressWin::setTitle(const QString &text)
{
	ui->labTitle->setText(text);
}

void ProgressWin::enableCancelButton(bool state)
{
	ui->btnCancel->setEnabled(state);
}
