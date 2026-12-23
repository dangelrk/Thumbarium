// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "job.h"

Job::Job(QObject *parent) : QThread(parent)
{
	qRegisterMetaType<JobProgress>();
}

Job::~Job()
{
	stop();
}

void Job::stop()
{
	cancel();
	wait();
}

void Job::run()
{
	mResult = work();
}

Job::Result Job::fail(const QString &text)
{
	mErrorText = text;
	return Failed;
}

// at most ten times a second, more only slows the window down
void Job::report(const JobProgress &state, bool force)
{
	if(!force && mLastReport.isValid() && (mLastReport.elapsed() < 100)) return;

	mLastReport.start();
	emit progress(state);
}
