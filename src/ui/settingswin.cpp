// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "settingswin.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QMessageBox>

#include <algorithm>

// A list to choose from. A value of the catalog that is not in it is added.
static QComboBox *choices(QList<int> values, int current, const QString &suffix)
{
	QComboBox *box = new QComboBox;

	if(!values.contains(current)) values << current;
	std::sort(values.begin(), values.end());
	for(int value : std::as_const(values)) box->addItem(QString::number(value) + suffix, value);
	box->setCurrentIndex(box->findData(current));

	return box;
}

SettingsWin::SettingsWin(SettingsRecord *settings, QWidget *parent) : QDialog(parent), mSettings(settings)
{
	const MediaSettings values = settings->values();

	setWindowTitle(tr("Settings of this catalog"));

	mThumbSize	 = choices({128, 160, 192, 256, 320, 384, 512}, values.thumbSize, tr(" pixels"));
	mPreviewSize = choices({480, 640, 800, 1024, 1280, 1600, 1920, 2560, 3840}, values.previewSize, tr(" pixels"));
	mDocumentSize = choices({640, 800, 1024, 1280, 1600, 1920, 2560, 3840}, values.documentSize, tr(" pixels"));
	mFrameSize	 = choices({240, 320, 480, 640, 800, 960, 1280, 1920}, values.frameSize, tr(" pixels"));
	mFrames		 = choices({1, 5, 10, 15, 20, 25, 30, 40, 50, 75, 100}, values.framesPerVideo, QString());
	mQuality	 = choices({30, 40, 50, 60, 70, 80, 90, 100}, values.quality, " %");

	QLabel *note = new QLabel(tr("The longest side is given. Larger previews make the catalog file larger. Changes apply to files read from now on."));
	note->setWordWrap(true);

	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	connect(buttons, &QDialogButtonBox::accepted, this, &SettingsWin::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &SettingsWin::reject);

	QFormLayout *layout = new QFormLayout(this);
	layout->addRow(tr("Thumbnails:"), mThumbSize);
	layout->addRow(tr("Photo previews:"), mPreviewSize);
	layout->addRow(tr("PDF previews (page 1):"), mDocumentSize);
	layout->addRow(tr("Film pictures:"), mFrameSize);
	layout->addRow(tr("Pictures per film:"), mFrames);
	layout->addRow(tr("JPEG quality:"), mQuality);
	layout->addRow(note);
	layout->addRow(buttons);
}

void SettingsWin::accept()
{
	MediaSettings values;

	values.thumbSize	  = mThumbSize->currentData().toInt();
	values.previewSize	  = mPreviewSize->currentData().toInt();
	values.documentSize	  = mDocumentSize->currentData().toInt();
	values.frameSize	  = mFrameSize->currentData().toInt();
	values.framesPerVideo = mFrames->currentData().toInt();
	values.quality		  = mQuality->currentData().toInt();
	const MediaSettings before = mSettings->values();
	mSettings->setValues(values);

	if(!mSettings->save()) {
		mSettings->setValues(before);
		QMessageBox::critical(this, windowTitle(), tr("The settings could not be saved."));
		return;
	}
	QDialog::accept();
}
