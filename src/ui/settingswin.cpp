// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "settingswin.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QMessageBox>
#include <QSpinBox>

static QSpinBox *spinBox(int minimum, int maximum, int step, int value, const QString &suffix)
{
	QSpinBox *box = new QSpinBox;

	box->setRange(minimum, maximum);
	box->setSingleStep(step);
	box->setValue(value);
	box->setSuffix(suffix);

	return box;
}

SettingsWin::SettingsWin(SettingsRecord *settings, QWidget *parent) : QDialog(parent), mSettings(settings)
{
	const MediaSettings values = settings->values();

	setWindowTitle(tr("Settings of this catalog"));

	mThumbSize	 = spinBox(64, 512, 32, values.thumbSize, tr(" pixels"));
	mPreviewSize = spinBox(256, 4096, 64, values.previewSize, tr(" pixels"));
	mFrameSize	 = spinBox(128, 1920, 32, values.frameSize, tr(" pixels"));
	mFrames		 = spinBox(1, 100, 1, values.framesPerVideo, QString());
	mQuality	 = spinBox(30, 100, 5, values.quality, " %");

	QLabel *note = new QLabel(tr("The longest side is given. Larger previews make the catalog file larger. Changes apply to files read from now on."));
	note->setWordWrap(true);

	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	connect(buttons, &QDialogButtonBox::accepted, this, &SettingsWin::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &SettingsWin::reject);

	QFormLayout *layout = new QFormLayout(this);
	layout->addRow(tr("Thumbnails:"), mThumbSize);
	layout->addRow(tr("Photo previews:"), mPreviewSize);
	layout->addRow(tr("Film pictures:"), mFrameSize);
	layout->addRow(tr("Pictures per film:"), mFrames);
	layout->addRow(tr("JPEG quality:"), mQuality);
	layout->addRow(note);
	layout->addRow(buttons);
}

void SettingsWin::accept()
{
	MediaSettings values;

	values.thumbSize	  = mThumbSize->value();
	values.previewSize	  = mPreviewSize->value();
	values.frameSize	  = mFrameSize->value();
	values.framesPerVideo = mFrames->value();
	values.quality		  = mQuality->value();
	mSettings->setValues(values);

	if(!mSettings->save()) {
		QMessageBox::critical(this, windowTitle(), tr("The settings could not be saved."));
		return;
	}
	QDialog::accept();
}
