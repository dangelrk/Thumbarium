// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "settingswin.h"
#include "ui_settingswin.h"

#include "appsettings.h"
#include <QFileDialog>

SettingsWin::SettingsWin(QWidget *parent, SettingsRecord *dbsettings) :
	QDialog(parent), mDBSettings(dbsettings),
	ui(new Ui::SettingsWin)
{
	ui->setupUi(this);
	setWindowFlags(Qt::Tool);

	AppSettings settings;

	#if defined(Q_OS_WIN32)
		settings.beginGroup("WINDOWS");
	#elif defined(Q_OS_LINUX)
		settings.beginGroup("LINUX");
	#endif

	ui->edtDcRawExe->setText(settings.value("DCRAW").toString());
	ui->edtFfMpegExe->setText(settings.value("FFMPEG").toString());
	ui->edtFfProbeExe->setText(settings.value("FFPROBE").toString());
	ui->edtMediaInfoExe->setText(settings.value("MEDIAINFO").toString());

	settings.endGroup();

	mLastFolderIconWidth     = settings.value("FolderIconW", 32).toInt();
	mLastFolderIconHeight    = settings.value("FolderIconH", 32).toInt();
	mLastThumbnailIconWidth  = settings.value("ThumbnailIconW", 64).toInt();
	mLastThumbnailIconHeight = settings.value("ThumbnailIconH", 64).toInt();

	ui->edtFolderIconWidth->setValue(mLastFolderIconWidth);
	ui->edtFolderIconHeight->setValue(mLastFolderIconHeight);
	ui->edtThumbnailIconWidth->setValue(mLastThumbnailIconWidth);
	ui->edtThumbnailIconHeight->setValue(mLastThumbnailIconHeight);

	ui->chkFolderIconAspect->setChecked(settings.value("FolderIconAspect", false).toBool());
	ui->chkThumbnailIconAspect->setChecked(settings.value("ThumbnailIconAspect", false).toBool());

	ui->cmbPreviewQuality->setCurrentIndex(settings.value("PreviewQuality", 0).toInt());

	if(mDBSettings != nullptr) {
		mLastThumbnailStoreWidth  = mDBSettings->getThumbnailWidth();
		mLastThumbnailStoreHeight = mDBSettings->getThumbnailHeight();

		ui->edtThumbnailStoreWidth->setValue(mLastThumbnailStoreWidth);
		ui->edtThumbnailStoreHeight->setValue(mLastThumbnailStoreHeight);
		ui->chkThumbnailStoreAspect->setChecked(mDBSettings->getThumbnailAspect());
		ui->edtCompression->setValue(mDBSettings->getThumbnailCompression());
		ui->edtThumbnailCount->setValue(mDBSettings->getThumbnailsPerVideo());
	} else {
		ui->tabCategories->setTabEnabled(1, false);
	}
}

SettingsWin::~SettingsWin()
{
	delete ui;
}

QString SettingsWin::selectExe(const QString &caption)
{
	QString exeName;

	#if defined(Q_OS_WIN32)
		exeName = QFileDialog::getOpenFileName(this, caption, "", tr("Executable (*.exe)"));
	#elif defined(Q_OS_LINUX)
		exeName = QFileDialog::getOpenFileName(this, caption);
	#endif

	return exeName;
}

void SettingsWin::on_btnSelectDcRaw_clicked()
{
	QString exeName = selectExe(tr("Select DCRAW executable:"));
	if(!QFile::exists(exeName)) return;

	ui->edtDcRawExe->setText(exeName);
}

void SettingsWin::on_btnSelectFfProbe_clicked()
{
	QString exeName = selectExe(tr("Select FFPROBE executable:"));
	if(!QFile::exists(exeName)) return;

	ui->edtFfProbeExe->setText(exeName);
}

void SettingsWin::on_btnSelectFfMpeg_clicked()
{
	QString exeName = selectExe(tr("Select FFMPEG executable:"));
	if(!QFile::exists(exeName)) return;

	ui->edtFfMpegExe->setText(exeName);
}

void SettingsWin::on_btnSelectMediaInfo_clicked()
{
	QString exeName = selectExe(tr("Select MEDIAINFO executable:"));
	if(!QFile::exists(exeName)) return;

	ui->edtMediaInfoExe->setText(exeName);
}

void SettingsWin::on_btnSave_clicked()
{
	AppSettings settings;

	#if defined(Q_OS_WIN32)
		settings.beginGroup("WINDOWS");
	#elif defined(Q_OS_LINUX)
		settings.beginGroup("LINUX");
	#endif

	settings.setValue("DCRAW", ui->edtDcRawExe->text());
	settings.setValue("FFMPEG", ui->edtFfMpegExe->text());
	settings.setValue("FFPROBE", ui->edtFfProbeExe->text());
	settings.setValue("MEDIAINFO", ui->edtMediaInfoExe->text());

	settings.endGroup();

	settings.setValue("FolderIconW", ui->edtFolderIconWidth->value());
	settings.setValue("FolderIconH", ui->edtFolderIconHeight->value());
	settings.setValue("FolderIconAspect", ui->chkFolderIconAspect->isChecked());
	settings.setValue("ThumbnailIconW", ui->edtThumbnailIconWidth->value());
	settings.setValue("ThumbnailIconH", ui->edtThumbnailIconHeight->value());
	settings.setValue("ThumbnailIconAspect", ui->chkThumbnailIconAspect->isChecked());
	settings.setValue("PreviewQuality", ui->cmbPreviewQuality->currentIndex());

	if(mDBSettings != nullptr) {
		mDBSettings->setThumbnailAspect(ui->chkThumbnailStoreAspect->isChecked());
		mDBSettings->setThumbnailCompression(ui->edtCompression->value());
		mDBSettings->setThumbnailWidth(ui->edtThumbnailStoreWidth->value());
		mDBSettings->setThumbnailHeight(ui->edtThumbnailStoreHeight->value());
		mDBSettings->setThumbnailsPerVideo(ui->edtThumbnailCount->value());

		mDBSettings->save();
	}

	done(1);
}

void SettingsWin::on_btnCancel_clicked()
{
	done(0);
}

void SettingsWin::on_edtFolderIconWidth_valueChanged(int arg1)
{
	if(ui->chkFolderIconAspect->isChecked()) {
		ui->edtFolderIconHeight->setValue((int)((arg1 * mLastFolderIconHeight) / mLastFolderIconWidth));
	}
	mLastFolderIconWidth = arg1;
}

void SettingsWin::on_edtFolderIconHeight_valueChanged(int arg1)
{
	if(ui->chkFolderIconAspect->isChecked()) {
		ui->edtFolderIconWidth->setValue((int)((arg1 * mLastFolderIconWidth) / mLastFolderIconHeight));
	}
	mLastFolderIconHeight = arg1;
}

void SettingsWin::on_edtThumbnailIconWidth_valueChanged(int arg1)
{
	if(ui->chkThumbnailIconAspect->isChecked()) {
		ui->edtThumbnailIconHeight->setValue((int)((arg1 * mLastThumbnailIconHeight) / mLastThumbnailIconWidth));
	}
	mLastThumbnailIconWidth = arg1;
}

void SettingsWin::on_edtThumbnailIconHeight_valueChanged(int arg1)
{
	if(ui->chkThumbnailIconAspect->isChecked()) {
		ui->edtThumbnailIconWidth->setValue((int)((arg1 * mLastThumbnailIconWidth) / mLastThumbnailIconHeight));
	}
	mLastThumbnailIconHeight = arg1;
}

void SettingsWin::on_edtThumbnailStoreWidth_valueChanged(int arg1)
{
	if(ui->chkThumbnailStoreAspect->isChecked()) {
		ui->edtThumbnailStoreHeight->setValue((int)((arg1 * mLastThumbnailStoreHeight) / mLastThumbnailStoreWidth));
	}
	mLastThumbnailStoreWidth = arg1;
}

void SettingsWin::on_edtThumbnailStoreHeight_valueChanged(int arg1)
{
	if(ui->chkThumbnailStoreAspect->isChecked()) {
		ui->edtThumbnailStoreWidth->setValue((int)((arg1 * mLastThumbnailStoreWidth) / mLastThumbnailStoreHeight));
	}
	mLastThumbnailStoreHeight = arg1;
}
