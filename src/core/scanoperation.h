// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#pragma once

#include "progresswin.h"

#include <QObject>

class ScanOperation : public QObject
{
	Q_OBJECT

	public:
		ScanOperation(QObject *parent = 0);
		virtual ~ScanOperation();

		inline bool isCancelRequested() const { return mCancelRequested; }

	private slots:
		void cancelOperation();

	protected:
		ProgressWin	*mProgWin;

	private:
		bool mCancelRequested;
};
