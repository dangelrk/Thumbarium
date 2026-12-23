// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QElapsedTimer>
#include <QThread>

#include <atomic>

// State of a long operation, for the progress window
struct JobProgress {
	QString step;				// "Reading files"
	QString item;				// current file
	qint64	count	  = 0;		// items done ...
	qint64	total	  = -1;		// ... of how many, -1 while still unknown
	double	fraction  = -1.0;	// 0..1 by effort, -1 while still unknown
	int		errors	  = 0;
};

// A long operation in its own thread, with progress and cancelling. A job
// opens its own catalog connection; it must not touch widgets.
class Job : public QThread
{
	Q_OBJECT

	public:
		enum Result {
			Succeeded,
			Cancelled,
			Failed
		};

		explicit Job(QObject *parent = nullptr);
		~Job() override;

		Result	result() const { return mResult; }		// valid once finished
		QString errorText() const { return mErrorText; }
		virtual QString title() const = 0;

		bool isCancelled() const { return mCancelled; }

	public slots:
		void cancel() { mCancelled = true; }

	signals:
		void progress(const JobProgress &state);

	protected:
		virtual Result work() = 0;

		// Every final class calls this in its destructor: work() still uses its
		// members, in ~Job() they would be gone already
		void stop();

		Result fail(const QString &text);
		void   report(const JobProgress &state, bool force = false);

	private:
		std::atomic<bool> mCancelled{false};
		Result			  mResult = Failed;
		QString			  mErrorText;
		QElapsedTimer	  mLastReport;

		void run() final;
};

Q_DECLARE_METATYPE(JobProgress)
