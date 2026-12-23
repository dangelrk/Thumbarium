// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "scanwin.h"
#include "ui_scanwin.h"

#include "database.h"
#include "scanmedia.h"

#include <QFileDialog>
#include <QMessageBox>

ScanWin::ScanWin(QWidget *parent, DataBase *db) :
	QDialog(parent), mDB(db),
	ui(new Ui::ScanWin)
{
	ui->setupUi(this);
	setWindowFlags(Qt::Tool);
	ui->btnScan->setEnabled(false);
}

ScanWin::~ScanWin()
{
	delete ui;
}

void ScanWin::on_btnScan_clicked()
{
//	setEnabled(false);

	if(mDB->folderExists(mMediaName, FolderRecord::TopLevel)) {
		QMessageBox::critical(this, tr("Duplicate media name"), tr("A media with the name %1 already exists. Please use another name.").arg(mMediaName));
		setEnabled(true);
		ui->edtMediaName->setFocus();
		return;
	}

	ScanMedia *sm = new ScanMedia(0, mDB);
	if(sm != nullptr) {
		sm->setBasePath(mDirName);
		sm->setMediaName(mMediaName);
		sm->setType((FolderRecord::Type)(ui->cmbType->currentIndex()));

		bool res = sm->exec();
		if(!res) {
			setEnabled(true);
			return;
		}
	}

	done(1);
}

void ScanWin::on_btnCancel_clicked()
{
	done(0);
}

void ScanWin::on_btnBasePath_clicked()
{
	mDirName = QFileDialog::getExistingDirectory(this, tr("Select base directory"));
	ui->edtBasePath->setText(mDirName);
	enableScanButton();
}

void ScanWin::enableScanButton()
{
	if(QDir(mDirName).exists() && !mMediaName.isEmpty()) {
		ui->btnScan->setEnabled(true);
	} else {
		ui->btnScan->setEnabled(false);
	}
}

void ScanWin::on_edtBasePath_editingFinished()
{
	mDirName = ui->edtBasePath->text();
	enableScanButton();
}

void ScanWin::on_edtMediaName_textEdited(const QString &arg1)
{
	mMediaName = arg1;
	enableScanButton();
}
