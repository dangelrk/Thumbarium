// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include <QDialog>

#include "settingsrecord.h"

class QSpinBox;

// Settings of the open catalog
class SettingsWin : public QDialog
{
	Q_OBJECT

	public:
		SettingsWin(SettingsRecord *settings, QWidget *parent = nullptr);

		void accept() override;

	private:
		SettingsRecord *mSettings;
		QSpinBox	   *mThumbSize;
		QSpinBox	   *mPreviewSize;
		QSpinBox	   *mFrameSize;
		QSpinBox	   *mFrames;
		QSpinBox	   *mQuality;
};
