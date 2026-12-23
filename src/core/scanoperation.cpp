// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "scanoperation.h"

#include <QDebug>

ScanOperation::ScanOperation(QObject *parent) : QObject(parent)
{
	mProgWin		 = new ProgressWin(0, this);
	mCancelRequested = false;
}

ScanOperation::~ScanOperation()
{
	if(mProgWin != nullptr) delete mProgWin;
}

void ScanOperation::cancelOperation()
{
qDebug() << "cancel requested";
	mCancelRequested = true;
}
