// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "pace.h"

static const qint64 RecentTime	  = 60 * 1000;
static const int	RecentFiles	  = 5;			// at least, a film may take minutes
static const qint64 FirstTime	  = 5 * 1000;	// an estimate needs some data first
static const double MostMeasured  = 200.0;		// files of a type, then the older ones count half
static const double MostTime	  = 10 * 60 * 1000.0;

double Pace::effort(FileType::Generic type)
{
	switch(type) {
		case FileType::GT_VIDEO:	return 12.0;
		case FileType::GT_RAWIMAGE:
		case FileType::GT_DOCUMENT:
		case FileType::GT_COMIC:
		case FileType::GT_FONT:		return 2.0;
		case FileType::GT_IMAGE:	return 1.0;
		default:					return 0.2;
	}
}

void Pace::clear()
{
	*this = Pace();
}

void Pace::addTotal(FileType::Generic type, qint64 files, qint64 bytes)
{
	mTypes[type].total += files;
	mTotalBytes += bytes;
}

void Pace::start(qint64 now)
{
	mStart	  = now;
	mExcluded = 0;
	mLast	  = 0;
	mSamples  = {Sample()};
}

void Pace::add(const QList<File> &files, int threads, qint64 now)
{
	if(files.isEmpty()) return;

	mThreads = qMax(1, threads);
	for(const File &file : files) {
		Type &type = mTypes[file.type];
		if(type.files >= MostMeasured) {
			type.files /= 2.0;
			type.held  /= 2.0;
			type.work  /= 2.0;
		}
		type.done++;
		type.files += 1.0;
		type.held  += file.held;
		type.work  += file.work;
		mBytes	   += file.size;
	}
	mFiles += files.size();

	// several readers share the drive, storing takes its time as well: how much longer
	// it takes than the files alone would
	const qint64 time	= active(now);
	const double effort = perEffort();
	if(mTime > MostTime) {
		mTime /= 2.0;
		mCost /= 2.0;
	}
	mTime += qMax<qint64>(0, time - mLast);
	for(const File &file : files) mCost += cost(file.type, mTypes.value(file.type), effort);
	mLast = qMax(mLast, time);

	mSamples << Sample{mLast, mBytes, mFiles};
	const auto isEnough = [this](const Sample &from) { return (mLast - from.time >= RecentTime) && (mFiles - from.files >= RecentFiles); };
	while((mSamples.size() > 2) && isEnough(mSamples.at(1))) mSamples.removeFirst();
	const Sample &from	  = mSamples.constFirst();
	const double  seconds = (mLast - from.time) / 1000.0;
	if((mLast < FirstTime) || (seconds <= 0.0)) return;
	mRecentBytes = (mBytes - from.bytes) / seconds;
	mRecentFiles = (mFiles - from.files) / seconds;
}

double Pace::bytesPerSecond(qint64 now) const
{
	const qint64 time = active(now);

	return (time < FirstTime) ? 0.0 : mBytes * 1000.0 / time;
}

// What a photo would cost, by all that was measured
double Pace::perEffort() const
{
	double time = 0.0, all = 0.0;

	for(auto it = mTypes.cbegin(); it != mTypes.cend(); ++it) {
		if(it->files <= 0.0) continue;
		time += measured(*it) * it->files;
		all	 += effort(it.key()) * it->files;
	}
	return (all > 0.0) ? time / all : 0.0;
}

// The first files of a type may be unusual ones
double Pace::cost(FileType::Generic generic, const Type &type, double perEffort) const
{
	const double guess = effort(generic) * perEffort, weight = 2.0;

	return (type.files <= 0.0) ? guess : (measured(type) * type.files + guess * weight) / (type.files + weight);
}

double Pace::remaining() const
{
	if((mLast < FirstTime) || (mFiles < RecentFiles) || (mCost <= 0.0)) return -1.0;

	const double effort = perEffort();
	double		 rest	= 0.0;
	for(auto it = mTypes.cbegin(); it != mTypes.cend(); ++it) rest += qMax<qint64>(0, it->total - it->done) * cost(it.key(), *it, effort);
	return rest * mTime / mCost / 1000.0;
}

QList<Pace::Part> Pace::parts() const
{
	QList<Part> result;

	const auto add = [&](FileType::Generic type) {
		const auto found = mTypes.constFind(type);
		if((found != mTypes.cend()) && (found->total > 0)) result << Part{type, qMin(found->done, found->total), found->total};
	};
	for(FileType::Generic type : FileType::groups()) add(type);
	add(FileType::GT_UNKNOWN);
	return result;
}
