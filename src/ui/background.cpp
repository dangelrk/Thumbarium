// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "background.h"

#include <QEventLoop>
#include <QProgressDialog>
#include <QThread>
#include <QTimer>

static const int Unnoticed = 300;		// ms

bool Background::run(QWidget *parent, const QString &text, const std::function<void()> &work)
{
	QThread		   *thread = QThread::create(work);
	QEventLoop		loop;
	QProgressDialog dialog(text, QProgressDialog::tr("Cancel"), 0, 0, parent);
	bool			ended = false;

	dialog.setWindowModality(Qt::ApplicationModal);
	dialog.setAutoReset(false);
	dialog.setMinimumDuration(24 * 3600 * 1000);		// exec() shows it
	QObject::connect(thread, &QThread::finished, &loop, [&] {
		ended = true;
		loop.quit();
		dialog.accept();
	});
	QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
	thread->start();		// not to be used from here on

	// nothing the user does may come in between
	QTimer::singleShot(Unnoticed, &loop, &QEventLoop::quit);
	loop.exec(QEventLoop::ExcludeUserInputEvents);
	if(!ended) dialog.exec();

	return ended;
}
