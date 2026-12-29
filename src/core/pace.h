// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QList>
#include <QMap>

#include "filetype.h"

// How fast files are being read, and how long the rest will take. What a file costs is
// measured for each type, as a film takes many times as long as a photo.
//
// All times are in ms. "now" is given by the caller and never goes back.
class Pace
{
	public:
		// "held": the drive was needed that long and nobody else could read, 0 if others can
		// "work": all of it, without waiting for others
		struct File {
			FileType::Generic type = FileType::GT_UNKNOWN;
			qint64			  size = 0;
			qint64			  held = 0;
			qint64			  work = 0;
		};
		struct Part {
			FileType::Generic type	= FileType::GT_UNKNOWN;
			qint64			  done	= 0;
			qint64			  total = 0;
		};

		void clear();
		void addTotal(FileType::Generic type, qint64 files, qint64 bytes);
		void start(qint64 now);
		void exclude(qint64 ms) { mExcluded += ms; }		// nothing could be read, e.g. without the medium
		void add(const QList<File> &files, int threads, qint64 now);		// these are done

		qint64		bytes() const { return qMin(mBytes, mTotalBytes); }		// size of the files that are done
		qint64		totalBytes() const { return mTotalBytes; }
		double		bytesPerSecond(qint64 now) const;		// since the start, 0 while unknown
		double		recentBytes() const { return mRecentBytes; }	// per second, 0 while unknown
		double		recentFiles() const { return mRecentFiles; }
		double		remaining() const;		// seconds, -1 while unknown
		QList<Part> parts() const;			// in the order to show them, the others last

		// rough effort of a file compared to a photo, as long as nothing is measured
		static double effort(FileType::Generic type);

	private:
		struct Type {
			qint64 done	 = 0, total = 0;
			double files = 0.0, held = 0.0, work = 0.0;		// measured, older ones count less
		};
		struct Sample {
			qint64 time	 = 0;
			qint64 bytes = 0;
			qint64 files = 0;
		};
		QMap<FileType::Generic, Type> mTypes;
		QList<Sample> mSamples;
		qint64 mTotalBytes	= 0;
		qint64 mBytes		= 0;
		qint64 mFiles		= 0;
		qint64 mStart		= 0;
		qint64 mExcluded	= 0;
		qint64 mLast		= 0;
		int	   mThreads		= 1;
		double mRecentBytes = 0.0, mRecentFiles = 0.0;
		double mCost = 0.0, mTime = 0.0;		// by the measured costs, and what it really took

		qint64 active(qint64 now) const { return qMax<qint64>(0, now - mStart - mExcluded); }
		double measured(const Type &type) const { return qMax(type.held, type.work / mThreads) / type.files; }
		double perEffort() const;
		double cost(FileType::Generic generic, const Type &type, double perEffort) const;
};
