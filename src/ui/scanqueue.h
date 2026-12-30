// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QList>
#include <QObject>

#include "folderrecord.h"
#include "mediumrecord.h"
#include "scanjob.h"

// A medium that is to be read or refreshed, with everything the user chose for it. The
// job itself is made only when it is its turn.
struct ScanOrder {
	enum State {
		Waiting,
		Running,
		Paused,		// goes on when the user wants it to
		Done,
		Failed
	};

	quint64			number = 0;
	State			state  = Waiting;
	QString			name;				// in the catalog
	QString			path;
	MediumRecord	volume;				// what was there when the user chose it
	DataBase::Id	medium = 0;			// 0: not in the catalog yet
	QString			token;				// of the medium, as numbers are given again; a new one gets it at the start
	FolderRecord::Type			 type	= FolderRecord::FR_UNKNOWN;		// these for new ones only
	std::optional<TypeSelection> selection;
	ScanPart		part;				// empty: the whole medium
	bool			anyVolume	= false;
	bool			retryFailed = false;
	bool			retryDamaged = false;
	bool			contentOnly = false;
	int				threads		= 0;	// 0: as it suits the drive
	Drive::Kind		drive		= Drive::Automatic;

	// where it is now, not remembered
	QStringList		disks;				// empty: nobody has looked yet
	bool			missing		= false;	// not connected

	QString			text;				// how far it is, or how it ended
	QString			item;				// the file that is being read
	QString			details;			// how much of what is done, and how fast
	int				failed	 = 0;		// files that could not be read, since the program started
	double			fraction = -1.0;	// 0..1, -1 while unknown

	QString title() const;				// the name, and which part
	bool isOpen() const { return (state != Done) && (state != Failed); }
};

// The orders for the open catalog, in the order of their turn. Those that are not done are
// remembered for the next time; then they wait until the user continues them.
class ScanQueue : public QObject
{
	Q_OBJECT

	public:
		using QObject::QObject;

		void open(const QString &catalog, bool isNew);		// empty: none
		static void forget(const QString &catalog);		// what the settings know of it
		const QList<ScanOrder> &orders() const { return mOrders; }
		const ScanOrder *find(quint64 number) const;
		const ScanOrder *ofMedium(DataBase::Id medium) const;	// open ones only
		int				 count(ScanOrder::State state) const;
		QStringList		 newNames() const;						// not in the catalog yet

		quint64 add(ScanOrder order);
		void	change(quint64 number, const std::function<void(ScanOrder &)> &change);
		void	remove(quint64 number);
		void	removeMedium(DataBase::Id medium);
		void	renameMedium(DataBase::Id medium, const QString &name);
		void	move(quint64 number, int by);
		void	removeFinished();
		void	setAll(ScanOrder::State from, ScanOrder::State to);
		void	showProgress(quint64 number, const QString &text, const QString &item, const QString &details, double fraction);		// not remembered

	signals:
		void changed();
		void progressed(quint64 number);

	private:
		QString			 mKey;			// in the settings
		QList<ScanOrder> mOrders;
		quint64			 mLast = 0;

		int	 indexOf(quint64 number) const;
		void save();
};
