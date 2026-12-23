// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QDialog>

#include "tags.h"

class QPushButton;

// Choose the colours of the tags; a click changes them at once
class TagColorsWin : public QDialog
{
	Q_OBJECT

	public:
		// "used": tags of the files being shown, added to the common ones
		explicit TagColorsWin(const QList<Tag> &used, QWidget *parent = nullptr);

	signals:
		void changed();

	private:
		QList<QPair<Tag, QPushButton *>> mButtons;

		void choose(const Tag &tag);
		void update();
};
