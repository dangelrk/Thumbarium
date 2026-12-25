// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "database.h"

#include <functional>
#include <memory>

// Reads the catalog in a thread of its own with its own connection, so that the
// window never waits for a disk or a network. Tasks run one after the other. They
// may write as well, see MainWin::write().
// Lives in the main thread.
class CatalogReader
{
	struct State;

	public:
		// What a task gets to work with
		class Reading
		{
			public:
				DataBase &db;

				bool isStopped() const;
				// Runs in the main thread, unless the task was replaced meanwhile
				void deliver(const std::function<void()> &function) const;

			private:
				friend class CatalogReader;
				Reading(DataBase &base, const std::shared_ptr<State> &state, quint64 number) : db(base), mState(state), mNumber(number) {}

				std::shared_ptr<State> mState;
				quint64				   mNumber;
		};
		// False: the catalog could not be read. It is opened again then and the task
		// runs once more. Reads should be short: they keep a scan from writing.
		typedef std::function<bool(const Reading &)> Task;
		typedef std::function<void()>				 Failed;	// in the main thread

		explicit CatalogReader(const QString &catalog);
		// does not wait forever for a network drive that is gone
		~CatalogReader();
		// ends as soon as possible; before several are deleted, so that they do not wait one after the other
		void quit();

		CatalogReader(const CatalogReader &) = delete;
		CatalogReader &operator=(const CatalogReader &) = delete;

		void add(const Task &task, const Failed &failed = nullptr);
		void replace(const Task &task, const Failed &failed = nullptr);		// instead of all others
		void cancel();		// nothing of what was asked before is delivered any more

		const QString &catalog() const { return mCatalog; }

	private:
		QString				   mCatalog;
		std::shared_ptr<State> mState;

		static void run(const std::shared_ptr<State> &state, const QString &catalog);
};
