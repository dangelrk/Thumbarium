// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "catalogreader.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QMutex>
#include <QQueue>
#include <QThread>
#include <QWaitCondition>

#include <atomic>
#include <limits>

static const int Tries = 4;			// with a second in between
static const int Patience = 200;	// ms, for the thread to end

struct CatalogReader::State {
	struct Work {
		quint64 number = 0;
		Task	task;
		Failed	failed;
	};

	QMutex				 mutex;
	QWaitCondition		 wake;
	QQueue<Work>		 queue;
	quint64				 last = 0;
	std::atomic<quint64> oldest{0};		// earlier ones are no longer wanted
	std::atomic<bool>	 quit{false};
	QThread				*thread = nullptr;
	QElapsedTimer		 since;		// when it should have ended
};

bool CatalogReader::Reading::isStopped() const
{
	return mState->quit || (mNumber < mState->oldest);
}

void CatalogReader::Reading::deliver(const std::function<void()> &function) const
{
	// "oldest" and "quit" only change in the main thread, so this cannot come too late
	QMetaObject::invokeMethod(QCoreApplication::instance(), [state = mState, number = mNumber, function] {
		if(!state->quit && (number >= state->oldest)) function();
	}, Qt::QueuedConnection);
}

CatalogReader::CatalogReader(const QString &catalog) : mCatalog(catalog), mState(std::make_shared<State>())
{
	mState->thread = QThread::create([state = mState, catalog] { run(state, catalog); });
	mState->thread->start();
}

void CatalogReader::quit()
{
	QMutexLocker lock(&mState->mutex);

	if(!mState->quit) mState->since.start();
	mState->quit = true;
	mState->queue.clear();
	mState->wake.wakeAll();
}

CatalogReader::~CatalogReader()
{
	QThread *thread = mState->thread;

	quit();
	// It may be stuck in a network drive that is gone. Then it ends some time later
	// and nobody notices, as it owns everything it uses.
	if(thread->wait(QDeadlineTimer(qMax<qint64>(0, Patience - mState->since.elapsed())))) delete thread;
	else					   QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
}

void CatalogReader::add(const Task &task, const Failed &failed)
{
	QMutexLocker lock(&mState->mutex);

	mState->queue.enqueue({++mState->last, task, failed});
	mState->wake.wakeAll();
}

void CatalogReader::cancel()
{
	QMutexLocker lock(&mState->mutex);

	mState->queue.clear();
	mState->oldest = mState->last + 1;
	mState->wake.wakeAll();
}

void CatalogReader::replace(const Task &task, const Failed &failed)
{
	cancel();
	add(task, failed);
}

void CatalogReader::run(const std::shared_ptr<State> &state, const QString &catalog)
{
	DataBase db;
	bool	 ready = false;

	while(true) {
		State::Work work;
		{
			QMutexLocker lock(&state->mutex);
			while(!state->quit && state->queue.isEmpty()) state->wake.wait(&state->mutex);
			if(state->quit) break;
			work = state->queue.dequeue();
		}

		const Reading reading(db, state, work.number);
		bool		  done = false;
		for(int i = 0; !done && (i < Tries) && !reading.isStopped(); i++) {
			if(i > 1) {
				QMutexLocker lock(&state->mutex);
				if(!reading.isStopped()) state->wake.wait(&state->mutex, 1000);
				if(reading.isStopped()) break;
			}
			if(!ready) {
				db.setFile(catalog);
				ready = (db.isValid() || db.init()) && db.open();
			}
			done = ready && work.task(reading);
			if(!done && !reading.isStopped()) {		// the connection may be useless now
				db.close();
				ready = false;
			}
		}
		if(!done && work.failed) reading.deliver(work.failed);
	}
}
