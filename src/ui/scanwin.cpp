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
	if(mDB->folderExists(mMediaName, FolderRecord::TopLevel)) {
		QMessageBox::critical(this, tr("Duplicate media name"), tr("A media with the name %1 already exists. Please use another name.").arg(mMediaName));
		ui->edtMediaName->setFocus();
		return;
	}

	ScanMedia scan(nullptr, mDB);
	scan.setBasePath(mDirName);
	scan.setMediaName(mMediaName);
	scan.setType((FolderRecord::Type)(ui->cmbType->currentIndex()));

	if(!scan.exec()) {
		if(!scan.isCancelRequested()) {
			QMessageBox::critical(this, tr("Scan failed"), tr("The medium could not be added to the catalog."));
		}
		return;
	}

	if(!scan.failedFiles().isEmpty()) {
		QMessageBox box(QMessageBox::Warning, tr("Scan finished"), tr("%n file(s) could not be read and have no preview.", nullptr, scan.failedFiles().size()), QMessageBox::Ok, this);
		box.setDetailedText(scan.failedFiles().join('\n'));
		box.exec();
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
