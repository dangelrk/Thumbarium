// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "entrymodel.h"

#include "entrydetail.h"
#include "entrymeta.h"
#include "filmrecord.h"
#include "naturalorder.h"
#include "albums.h"
#include "catalogsettings.h"
#include "series.h"
#include "tags.h"
#include "thumbnailrecord.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QMap>
#include <QSet>
#include <QSqlError>
#include <QTimer>
#include <QVariant>

#include <algorithm>
#include <numeric>

static const int ShownFiles = 50000;		// at once, more on demand
static const int Page		= 20000;		// files looked at with one query, a scan has to wait for it
static const int LongestLook = 200;			// ms with one query for a regular expression, others want to write
static const int FirstBatch = 100;			// ms; whatever is ready by then comes sorted in one go
static const int NextBatch	= 300;			// ms
static const int MostThumbs = 400;			// asked for at once
static const int LaterThumbs = 2000;		// a large screen shows this many small ones

static const char *Columns = "SELECT e.id, e.folder, e.filename, e.generictype, e.filesize, e.mtime, e.status, d.duration, d.taken, d.width, d.height, d.codec, d.cover, d.audio, d.pages, f.marks";
static const char *TextColumns = ", d.title, d.author, d.album, d.sealed, EXISTS (SELECT 1 FROM Meta m WHERE m.entry = e.id), d.extra";
static const char *Tables = " FROM Entry e LEFT JOIN Detail d ON d.entry = e.id LEFT JOIN Film f ON f.entry = e.id ";

// What is searched, and how far it got. Used by one task at a time, so nothing is locked.
struct EntrySearch {
	DataBase::Id	   folder = 0;
	EntryModel::Filter filter;			// text normalized
	int				   marks = 0;		// the text means these versions of a film, however they are written
	QRegularExpression pattern;
	bool			   whole = false;	// also the files of all folders below
	QSet<DataBase::Id> below;			// empty: the whole catalog
	bool			   byFolder = false;
	QList<DataBase::Id> folders;		// one after the other, if there are only few

	qsizetype		   next	   = 0;		// in "folders"
	DataBase::Id	   last	   = 0;		// file
	DataBase::Id	   highest = -1;	// in the catalog when the search began
	bool			   complete = false;	// up to "highest"
	QList<EntryModel::Item> found;		// not delivered yet
	mutable bool	   tooComplex = false;	// the regular expression, for at least one file
	QHash<QString, QString> texts;		// a few codecs and the like for thousands of files

	void setFilter(const EntryModel::Filter &wanted, const QRegularExpression &expression);
	bool matches(DataBase &db, const EntryModel::Item &item, const QSqlQuery &query) const;
	EntryModel::Item item(const QSqlQuery &query);

	// Lets SQLite sort out most of the files, that is much faster. May let through
	// too many, but never too few: matches() decides.
	QString		condition(const DataBase &db) const;
	QVariant	likePattern() const;

	// files with a number in a range, of one folder or of all
	bool prepare(const DataBase &db, QSqlQuery &query) const;
	void bind(const DataBase &db, QSqlQuery &query, DataBase::Id until) const;
};

struct EntryModel::HitCount {
	EntrySearch search;
	Hits		hits;
};

// The longest part of the text that looks the same however a name is written
static QString plainPart(const QString &text)
{
	QString best, run;

	for(const QChar c : text) {
		if((c.unicode() < 128) && (c != 'k') && (c != 'K') && (c != 's') && (c != 'S') && (c != ';') && (c != '`')) run += c;		// these have relatives, see Unicode case folding
		else																					 run.clear();
		if(run.size() > best.size()) best = run;
	}
	return best;
}

void EntrySearch::setFilter(const EntryModel::Filter &wanted, const QRegularExpression &expression)
{
	filter	= wanted;
	pattern = expression;
	marks	= filter.regex ? 0 : FilmTitle::searched(filter.text);
}

QVariant EntrySearch::likePattern() const
{
	QString part = filter.regex ? QString() : plainPart(filter.text);

	if(part.isEmpty()) return QVariant();
	part.replace('\\', "\\\\").replace('%', "\\%").replace('_', "\\_");
	return '%' + part + '%';
}

QString EntrySearch::condition(const DataBase &db) const
{
	QString result;

	switch(filter.type) {
		case EntryModel::AllFiles:		 break;
		case EntryModel::PhotosAndFilms: result = " AND e.generictype IN (1, 2, 3)"; break;
		case EntryModel::Photos:		 result = " AND e.generictype IN (1, 2)"; break;
		case EntryModel::DuplicatePhotos: result = " AND e.generictype IN (1, 2)"; break;
		case EntryModel::DuplicateAlbums: result = " AND e.generictype = 4"; break;
		case EntryModel::Films:			 result = " AND e.generictype = 3"; break;
		case EntryModel::Music:			 result = " AND e.generictype = 4"; break;
		case EntryModel::Documents:		 result = " AND e.generictype IN (5, 6, 7)"; break;
		case EntryModel::Comics:		 result = " AND e.generictype = 10"; break;
		case EntryModel::Archives:		 result = " AND e.generictype = 8"; break;
		case EntryModel::Fonts:			 result = " AND e.generictype = 9"; break;
		case EntryModel::Unreadable:	 result = " AND e.status = 3"; break;
		case EntryModel::DuplicateSeries:
		case EntryModel::DuplicateFilms: result = " AND e.generictype = 3"; break;
	}
	if(likePattern().isValid()) {
		// "Open.Matte" for "open matte"
		const QString versions = (marks == 0) ? QString() : QString("(e.generictype = 3 AND (f.marks IS NULL OR f.marks & %1 = %1)) OR ").arg(marks);
		result += " AND (" + versions + "e.filename LIKE ? ESCAPE '\\' OR d.title LIKE ? ESCAPE '\\' OR d.author LIKE ? ESCAPE '\\' OR d.album LIKE ? ESCAPE '\\' OR d.extra LIKE ? ESCAPE '\\'";
		// details of these files alone, or all of them would be read again and again
		const QString details = " OR e.id IN (SELECT entry FROM Meta WHERE entry > ? AND entry <= ?";
		result += db.cipher().isActive() ? " OR d.sealed IS NOT NULL" + details + "))" : details + " AND value LIKE ? ESCAPE '\\'))";
	}
	return result;
}

bool EntrySearch::prepare(const DataBase &db, QSqlQuery &query) const
{
	// few columns if there is no text to look for: the others may be long
	const QString columns = QString(Columns) + (filter.text.isEmpty() ? "" : TextColumns) + Tables;

	return query.prepare(columns + (byFolder ? "WHERE e.folder = ? AND e.id > ? AND e.id <= ?" : "WHERE e.id > ? AND e.id <= ?") + condition(db) + " ORDER BY e.id" + (byFolder ? " LIMIT 20000" : ""));
}

void EntrySearch::bind(const DataBase &db, QSqlQuery &query, DataBase::Id until) const
{
	const QVariant part	 = likePattern();
	int			   bound = 0;

	if(byFolder) query.bindValue(bound++, folders.at(next));
	query.bindValue(bound++, last);
	query.bindValue(bound++, until);
	if(!part.isValid()) return;
	// see condition()
	for(int i = 0; i < 5; i++) query.bindValue(bound++, part);
	query.bindValue(bound++, last);
	query.bindValue(bound++, until);
	if(!db.cipher().isActive()) query.bindValue(bound++, part);
}

EntryModel::Item EntrySearch::item(const QSqlQuery &query)
{
	EntryModel::Item item;

	item.id		  = query.value(0).toLongLong();
	item.folder	  = query.value(1).toLongLong();
	item.name	  = query.value(2).toString();
	item.type	  = static_cast<FileType::Generic>(query.value(3).toInt());
	item.size	  = query.value(4).toLongLong();
	item.time	  = query.value(5).toLongLong();
	item.modified = item.time;
	item.status	  = static_cast<EntryRecord::Status>(query.value(6).toInt());
	item.duration = query.value(7).toLongLong();
	item.width	  = query.value(9).toInt();
	item.height	  = query.value(10).toInt();
	item.cover	  = query.value(12).toLongLong();
	item.pages	  = query.value(14).toInt();

	const QString codec = query.value(11).toString();
	item.codec = *texts.insert(codec, texts.value(codec, codec));
	if(item.type == FileType::GT_VIDEO) {
		const QString audio = query.value(13).toString();
		item.audio = *texts.insert(audio, texts.value(audio, audio));
		item.marks = query.isNull(15) ? FilmTitle::of(item.name).marks : query.value(15).toInt();
	}

	const QString taken = query.value(8).toString();
	if(!taken.isEmpty()) {
		const QDateTime time = QDateTime::fromString(taken, Qt::ISODate);
		if(time.isValid()) item.time = time.toSecsSinceEpoch();
	}

	return item;
}

bool EntrySearch::matches(DataBase &db, const EntryModel::Item &item, const QSqlQuery &query) const
{
	switch(filter.type) {
		case EntryModel::AllFiles:
			break;
		case EntryModel::PhotosAndFilms:
			if((item.type != FileType::GT_IMAGE) && (item.type != FileType::GT_RAWIMAGE) && (item.type != FileType::GT_VIDEO)) return false;
			break;
		case EntryModel::Photos:
		case EntryModel::DuplicatePhotos:
			if((item.type != FileType::GT_IMAGE) && (item.type != FileType::GT_RAWIMAGE)) return false;
			break;
		case EntryModel::Films:
		case EntryModel::DuplicateFilms:
		case EntryModel::DuplicateSeries:
			if(item.type != FileType::GT_VIDEO) return false;
			break;
		case EntryModel::Music:
		case EntryModel::DuplicateAlbums:
			if(item.type != FileType::GT_AUDIO) return false;
			break;
		case EntryModel::Documents:
			if((item.type != FileType::GT_DOCUMENT) && (item.type != FileType::GT_OFFICE) && (item.type != FileType::GT_TEXT)) return false;
			break;
		case EntryModel::Comics:
			if(item.type != FileType::GT_COMIC) return false;
			break;
		case EntryModel::Archives:
			if(item.type != FileType::GT_ARCHIVE) return false;
			break;
		case EntryModel::Fonts:
			if(item.type != FileType::GT_FONT) return false;
			break;
		case EntryModel::Unreadable:
			if(item.status != EntryRecord::ES_FAILED) return false;
			break;
	}

	if(!filter.fileType.isEmpty() && (Tags::typeName(item.name) != filter.fileType)) return false;

	if(filter.from.isValid() || filter.to.isValid()) {
		const QDate date = QDateTime::fromSecsSinceEpoch(item.time).date();
		if((item.time == 0) || (filter.from.isValid() && (date < filter.from)) || (filter.to.isValid() && (date > filter.to))) return false;
	}

	if(filter.text.isEmpty()) return true;
	const auto fits = [this](const QString &text) {
		const QString normal = text.normalized(QString::NormalizationForm_C);
		if(!filter.regex) return normal.contains(filter.text, Qt::CaseInsensitive);
		const QRegularExpressionMatch match = pattern.match(normal);
		// a very long text is too much even for good ones, that one is left out
		tooComplex = tooComplex || (!match.isValid() && (normal.size() <= 1000));
		return match.hasMatch();
	};
	if(fits(item.name)) return true;
	if((marks != 0) && (item.type == FileType::GT_VIDEO) && ((item.marks & marks) == marks)) return true;

	// title, author or artist, album
	for(int column : {16, 17, 18}) if(!query.isNull(column) && fits(query.value(column).toString())) return true;
	if(!query.isNull(21)) {
		const QStringList more = EntryDetail::unpack(query.value(21).toString());
		if(std::any_of(more.cbegin(), more.cend(), fits)) return true;
	}
	if(query.value(20).toBool()) {
		EntryMeta::Values details;
		if(EntryMeta::load(&db, item.id, details) && std::any_of(details.cbegin(), details.cend(), [&fits](const EntryMeta::Value &detail) { return fits(detail.value); })) return true;
	}
	if(query.isNull(19) || !db.cipher().isActive()) return false;
	const QStringList names = EntryDetail::names(&db, item.id, query.value(19).toByteArray());
	return std::any_of(names.cbegin(), names.cend(), [&fits](const QString &name) { return !name.isEmpty() && fits(name); });
}

// "together": copies of a film stay side by side, the groups in the order of their first ones
static void sortItems(QList<EntryModel::Item> &items, EntryModel::SortKey key, Qt::SortOrder sortOrder, bool together)
{
	const NaturalOrder			  natural;
	std::vector<QCollatorSortKey> names;
	QList<int>					  order(items.size());

	names.reserve(items.size());
	for(const EntryModel::Item &item : std::as_const(items)) names.push_back(item.key ? *item.key : natural.key(item.name));
	std::iota(order.begin(), order.end(), 0);

	// codecs by the name that is shown
	QMap<QString, int> codecs;
	if(key == EntryModel::SortCodec) {
		int place = 0;
		for(const EntryModel::Item &item : std::as_const(items)) codecs.insert(Tags::codecName(item.codec), 0);
		for(auto it = codecs.begin(); it != codecs.end(); ++it) it.value() = place++;
	}
	const QString language = Tags::audioLanguage();		// the same for all, it may be changed meanwhile

	const auto valueOf = [&](const EntryModel::Item &item) -> qint64 {
		switch(key) {
			case EntryModel::SortDate:	   return item.time;
			case EntryModel::SortSize:	   return item.size;
			case EntryModel::SortType:	   return item.type;
			case EntryModel::SortDuration: return item.duration;
			case EntryModel::SortResolution: return static_cast<qint64>(item.width) * item.height;
			case EntryModel::SortAudio:	   return Tags::audioRank((item.type == FileType::GT_AUDIO) ? item.codec : item.audio, language);
			case EntryModel::SortCodec:	   return codecs.value(Tags::codecName(item.codec));
			default:					   return 0;
		}
	};
	QList<qint64> values;
	values.reserve(items.size());
	for(const EntryModel::Item &item : std::as_const(items)) values << valueOf(item);
	std::sort(order.begin(), order.end(), [&](int a, int b) {
		if(items.at(a).isFolder != items.at(b).isFolder) return items.at(a).isFolder;
		if(sortOrder == Qt::DescendingOrder) std::swap(a, b);
		const qint64 x = values.at(a), y = values.at(b);
		if(x != y) return x < y;
		const int result = names[a].compare(names[b]);
		return (result != 0) ? (result < 0) : (items.at(a).id < items.at(b).id);
	});

	QList<EntryModel::Item> sorted;
	sorted.reserve(items.size());
	if(together && std::any_of(items.cbegin(), items.cend(), [](const EntryModel::Item &item) { return item.group != 0; })) {
		QHash<int, QList<int>> groups;
		QList<int>			   first;
		for(int i : std::as_const(order)) {
			QList<int> &group = groups[items.at(i).group];
			if(group.isEmpty()) first << items.at(i).group;
			group << i;
		}
		order.clear();
		for(qsizetype i = 0; i < first.size(); i++) {
			for(int member : std::as_const(groups[first.at(i)])) {
				items[member].shaded = (i % 2 == 0);
				order << member;
			}
		}
	} else {
		for(EntryModel::Item &item : items) item.shaded = false;
	}
	for(int i : std::as_const(order)) sorted.append(items.at(i));
	items = sorted;
}

EntryModel::EntryModel(QObject *parent) : QAbstractListModel(parent), mTree(std::make_shared<FolderTree>()), mLimit(ShownFiles)
{
	mThumbs.setMaxCost(256 * 1024);		// KiB, all that fit on a large screen

	// what is painted together is asked for together
	mThumbTimer = new QTimer(this);
	mThumbTimer->setSingleShot(true);
	mThumbTimer->setInterval(0);
	connect(mThumbTimer, &QTimer::timeout, this, &EntryModel::loadThumbs);

	// an empty list is better than the wrong files
	mStaleTimer = new QTimer(this);
	mStaleTimer->setSingleShot(true);
	mStaleTimer->setInterval(250);
	connect(mStaleTimer, &QTimer::timeout, this, [this] { if(mStale) replaceItems(folders()); });
}

EntryModel::~EntryModel() = default;

bool EntryModel::fileTypes(const CatalogReader::Reading &reading, FileTypes &types)
{
	QSet<QString> media, other;
	QSqlQuery	  query = reading.db.newQuery();
	DataBase::Id  last	= 0;

	query.setForwardOnly(true);
	if(!query.exec("SELECT max(id) FROM Entry") || !query.next()) return false;
	const DataBase::Id highest = query.value(0).toLongLong();

	// rtrim() takes away everything behind the last dot; "mod.intro" is a matter for FileType
	query.prepare("SELECT DISTINCT generictype, CASE WHEN filename LIKE 'mod.%' THEN lower(filename) ELSE lower(substr(filename, length(rtrim(filename, replace(filename, '.', ''))) + 1)) END FROM Entry WHERE id > ? AND id <= ? AND instr(filename, '.') > 0");
	for(; last < highest; last += Page) {
		if(reading.isStopped()) return false;
		query.bindValue(0, last);
		query.bindValue(1, last + Page);
		if(!query.exec()) return false;
		while(query.next()) {
			const QString value	 = query.value(1).toString();
			const QString ending = value.section('.', -1);
			const QString name	 = Tags::typeName(value.contains('.') ? value : '.' + value);

			if(query.value(0).toInt() != FileType::GT_UNKNOWN) {
				media << name;
			} else if(!ending.isEmpty() && (ending.size() <= 10) && std::all_of(ending.cbegin(), ending.cend(), [](QChar c) { return c.isLetterOrNumber(); })) {
				other << name;		// longer ones are rather a part of the name
			}
		}
		if(query.lastError().isValid()) return false;
		query.finish();
	}
	other -= media;

	types = {media.values(), other.values()};
	types.media.sort();
	types.other.sort();
	return true;
}

void EntryModel::setReaders(CatalogReader *list, CatalogReader *thumbs, CatalogReader *hits)
{
	mReader		 = list;
	mThumbReader = thumbs;
	mHitReader	 = hits;
	mTree		 = std::make_shared<FolderTree>();
	mChoice		 = DuplicateChoice();
	mOffline.clear();
	mFolder		 = FolderRecord::TopLevel;
	mNumber++;
	mSearch.reset();
	mHitCount.reset();
	mCounting = false;
	mHits.clear();
	emit hitsChanged();
	mAsked.clear();
	mLater.clear();
	mRestart = false;
	mThumbs.clear();
	mBusy	 = false;
	mHasMore = false;
	replaceItems({});
	emit stateChanged();
}

// Folders may have come or gone
void EntryModel::setTree(const FolderTreePointer &tree)
{
	mTree = tree;
}

QList<EntryModel::Item> EntryModel::folders() const
{
	QList<Item> result;
	const int	node = isSearch() ? -1 : mTree->find(mFolder);

	if(node < 0) return result;
	const QList<int> &children = mTree->nodes().at(node).children;
	for(int child : children) {
		const FolderTree::Node &folder = mTree->nodes().at(child);
		Item item;
		item.id			= folder.id;
		item.folder		= folder.id;
		item.name		= folder.name;
		item.isFolder	= true;
		item.folderType = folder.type;
		result << item;
	}
	return result;
}

void EntryModel::load(DataBase::Id folder, const Filter &filter, bool quietly)
{
	mFolder = folder;
	mFilter = filter;
	// blanks count in a regular expression, but alone they are no search
	mFilter.text = ((filter.regex && !filter.text.trimmed().isEmpty()) ? filter.text : filter.text.trimmed()).normalized(QString::NormalizationForm_C);
	// some expressions try billions of ways for a single name; this many take about 10 ms
	mPattern	 = filter.regex ? QRegularExpression("(*LIMIT_MATCH=1000000)" + mFilter.text, QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption) : QRegularExpression();
	mTooComplex	 = false;
	mShown		 = quietly ? qMax(mShown, mLimit) : mLimit;

	mRestart	 = false;
	countHits(quietly);

	mSearch			 = std::make_shared<EntrySearch>();
	mSearch->folder	 = folder;
	mSearch->setFilter(mFilter, mPattern);
	mSearch->whole	 = isSearch();
	if(mSearch->whole && (folder != FolderRecord::TopLevel)) {
		mSearch->below	 = mTree->below(folder);
		mSearch->highest = mTree->highestFile();		// later ones may be in folders that are not in the tree yet
		// a small part of the catalog: no need to look at all the rest
		if((mSearch->below.size() < 5000) && (mSearch->below.size() < mTree->nodes().size() / 10 + 2)) {
			mSearch->byFolder = true;
			mSearch->folders  = mSearch->below.values();
			std::sort(mSearch->folders.begin(), mSearch->folders.end());
		}
	} else if(!mSearch->whole) {
		mSearch->byFolder = true;
		mSearch->folders  = {folder};
	}

	if(!quietly) {
		mStale = true;
		mStaleTimer->start();
	}
	if(!mPattern.isValid() || (mReader == nullptr)) {
		if(mReader != nullptr) mReader->cancel();
		mNumber++;
		receive({}, true, true, quietly, true);
		return;
	}
	if(isDuplicates())	 startDuplicates(quietly);
	else if(mFilter.type == DuplicateSeries) startSeries(quietly);
	else if(mFilter.type == DuplicateAlbums) startAlbums(quietly);
	else				 start(quietly);
}

void EntryModel::loadMore()
{
	if(!mHasMore || mBusy) return;

	mShown += mLimit;
	// a folder is sorted as a whole
	if(isSearch() && !isGrouped()) start(false);
	else							  load(mFolder, mFilter, true);
}

void EntryModel::loadNew()
{
	if(isGrouped()) {
		// a new file may change any group: all again when the medium has been read
		if(!mBusy && mRestart) load(mFolder, mFilter, true);
		return;
	}
	countNewHits();
	if(mBusy || (mSearch == nullptr) || mHasMore || !canSearch()) return;
	if(!isSearch()) {
		load(mFolder, mFilter, true);
		return;
	}

	// not to the end because of an error: go on there
	if(!mSearch->complete) {
		if(mRestart) load(mFolder, mFilter, true);
		else		 start(false);
		return;
	}

	// everything new has a higher number
	if(mFolder != FolderRecord::TopLevel) mSearch->below = mTree->below(mFolder);
	mSearch->byFolder = false;
	mSearch->last	  = qMax(mSearch->last, mSearch->highest);
	mSearch->highest  = (mFolder == FolderRecord::TopLevel) ? -1 : qMax(mSearch->last, mTree->highestFile());
	start(false);
}

// Another folder does not change them. "quietly": the catalog may have changed
void EntryModel::countHits(bool quietly)
{
	if(mHitReader == nullptr) return;

	if(isGrouped()) {
		// startDuplicates() and startSeries() have them as well
		mHitReader->cancel();
		mHitCount.reset();
		mCounting = false;
		if(!(mHitFilter == mFilter) && !mHits.isEmpty()) {
			mHits.clear();
			emit hitsChanged();
		}
		mHitFilter = mFilter;
		return;
	}
	mHitFilter = Filter();

	const bool same = (mHitCount != nullptr) && (mHitCount->search.filter == mFilter);
	if(same && !quietly) return;

	mHitReader->cancel();
	mHitCount.reset();
	mCounting = false;
	if(!same && !mHits.isEmpty()) {
		mHits.clear();
		emit hitsChanged();
	}
	if(!isSearch() || !canSearch()) return;

	mHitCount				  = std::make_shared<HitCount>();
	mHitCount->search.setFilter(mFilter, mPattern);
	mHitCount->search.whole	  = true;
	startCount(quietly);
}

// What a scan has added since
void EntryModel::countNewHits()
{
	if(mCounting || mTooComplex) return;
	if(mHitCount == nullptr) {
		countHits(true);
		return;
	}
	mHitCount->search.highest = -1;
	startCount(true);
}

// Reads on where mHitCount is. Without "quietly" the numbers grow while it counts.
void EntryModel::startCount(bool quietly)
{
	const auto count = mHitCount;

	mCounting = true;
	mHitReader->add([this, count, quietly](const CatalogReader::Reading &reading) {
		EntrySearch	 &search = count->search;
		QSqlQuery	  query	 = reading.db.newQuery();
		QElapsedTimer timer;
		timer.start();

		query.setForwardOnly(true);
		if(search.highest < 0) {
			if(!query.exec("SELECT max(id) FROM Entry") || !query.next()) return false;
			search.highest = query.value(0).toLongLong();
			query.finish();
		}
		const auto send = [&](bool finished) {
			if(count->search.tooComplex) count->hits.clear();		// a part of them would be wrong
			reading.deliver([this, count, hits = count->hits, finished] {
				if(count != mHitCount) return;
				if(finished) mCounting = false;
				if(hits == mHits) return;
				mHits = hits;
				emit hitsChanged();
			});
			timer.restart();
		};

		if(!search.prepare(reading.db, query)) return false;
		while(search.last < search.highest) {
			if(reading.isStopped()) return false;
			DataBase::Id  until = qMin(search.last + Page, search.highest);
			QElapsedTimer look;
			look.start();
			Hits			   found;		// counted only if the whole page can be read
			search.bind(reading.db, query, until);
			if(!query.exec()) return false;
			for(int row = 1; query.next(); row++) {
				if((search.filter.regex || ((row & 255) == 0)) && reading.isStopped()) return false;
				const Item item = search.item(query);
				if(search.matches(reading.db, item, query)) found[item.folder]++;
				if(search.tooComplex) {
					send(true);
					return true;
				}
				if(search.filter.regex && (look.elapsed() > LongestLook)) {
					until = item.id;		// goes on there
					break;
				}
			}
			if(query.lastError().isValid()) return false;
			query.finish();
			for(auto it = found.cbegin(); it != found.cend(); ++it) count->hits[it.key()] += it.value();
			search.last = until;
			if(!quietly && (timer.elapsed() > NextBatch)) send(false);
		}
		send(true);
		return true;
	}, [this, count] {
		if(count != mHitCount) return;
		mHitCount.reset();		// from the beginning next time
		mCounting = false;
		emit failed();
	});
}

// Reads on where mSearch is. Without "quietly" the files come as they are found.
void EntryModel::start(bool quietly)
{
	const quint64 number = ++mNumber;
	const auto	  search = mSearch;
	const auto	  began	 = std::make_shared<bool>(false);		// something was delivered already
	const bool	  fresh	 = mStale || quietly;					// replaces what is shown
	const qsizetype room = mShown - (fresh ? 0 : fileCount());
	const auto	  taken	 = std::make_shared<qsizetype>(search->found.size());
	const SortKey		key	  = mSortKey;
	const Qt::SortOrder order = mSortOrder;

	search->complete = false;
	mBusy	  = true;
	mHasMore  = false;
	mProgress = 0.0;
	emit stateChanged();

	mReader->replace([this, number, search, began, fresh, room, taken, key, order, quietly](const CatalogReader::Reading &reading) {
		QSqlQuery	  query = reading.db.newQuery();
		QElapsedTimer timer;
		timer.start();

		query.setForwardOnly(true);
		if(search->highest < 0) {
			if(!query.exec("SELECT max(id) FROM Entry") || !query.next()) return false;
			search->highest = query.value(0).toLongLong();
			query.finish();
		}

		const auto send = [&](bool finished, bool more) {
			const double progress = finished ? 1.0 : search->byFolder ? static_cast<double>(search->next) / qMax<qsizetype>(1, search->folders.size()) : static_cast<double>(search->last) / qMax<DataBase::Id>(1, search->highest);
			const bool	 first	  = !*began;
			if(finished && first && fresh) sortItems(search->found, key, order, false);
			search->complete = finished && !more;
			reading.deliver([this, number, items = search->found, first = first && fresh, finished, quietly, progress, more, key, order, hard = search->tooComplex] {
				if(number != mNumber) return;
				mTooComplex = mTooComplex || hard;
				mProgress = progress;
				if(finished) mHasMore = more;
				receive(items, first, finished, quietly, finished && (key == mSortKey) && (order == mSortOrder));
			});
			*began = true;
			search->found.clear();
			timer.restart();
		};

		if(!search->prepare(reading.db, query)) return false;

		const NaturalOrder natural;
		while(search->byFolder ? (search->next < search->folders.size()) : (search->last < search->highest)) {
			if(reading.isStopped()) return false;
			const DataBase::Id until = search->byFolder ? search->highest : qMin(search->last + Page, search->highest);
			search->bind(reading.db, query, until);
			if(!query.exec()) return false;

			int			  count = 0;
			bool		  later = false;		// goes on with the next file
			QElapsedTimer look;
			look.start();
			while(!later && query.next()) {
				count++;
				if((search->filter.regex || ((count & 255) == 0)) && reading.isStopped()) return false;
				later = search->filter.regex && (look.elapsed() > LongestLook);
				Item item = search->item(query);
				const DataBase::Id before = search->last;
				search->last = item.id;
				if(!search->below.isEmpty() && !search->below.contains(item.folder)) continue;
				const bool hit = !search->whole || search->matches(reading.db, item, query);
				if(search->tooComplex) {
					send(true, false);
					return true;
				}
				if(!hit) continue;
				if(*taken >= room) {
					search->last = before;		// there are more
					send(true, true);
					return true;
				}
				(*taken)++;
				item.key = natural.key(item.name);
				search->found.append(item);
				if(!quietly && ((count & 255) == 0) && (timer.elapsed() > (*began ? NextBatch : FirstBatch))) send(false, false);
			}
			if(query.lastError().isValid()) return false;
			query.finish();
			if(later) {
				// search->last is the file it was at
			} else if(!search->byFolder) {
				search->last = until;
			} else if(count < 20000) {
				search->next++;
				search->last = 0;
			}
			if(!quietly && (timer.elapsed() > (*began ? NextBatch : FirstBatch))) send(false, false);
		}
		send(true, false);
		return true;
	}, [this, number, quietly, began] {
		if(number != mNumber) return;
		mBusy	 = false;
		mRestart = quietly && !*began;
		if(mStale) replaceItems(folders());
		emit stateChanged();
		emit failed();
	});
}

// Reads all films or photos that may have a partner, finds the groups and delivers those with a
// file that is searched. Photos have no title, only what is in them counts.
void EntryModel::startDuplicates(bool quietly)
{
	const quint64		number	 = ++mNumber;
	const auto			tree	 = mTree;
	const auto			below	 = mSearch->below;
	const Filter		filter	 = mFilter;
	const auto			pattern	 = mPattern;
	const SortKey		key		 = mSortKey;
	const Qt::SortOrder order	 = mSortOrder;
	const bool			together = mTogether;
	const int			room	 = mShown;
	const bool			photos	 = (mFilter.type == DuplicatePhotos);
	const auto			choice	 = mChoice;

	mBusy	  = true;
	mHasMore  = false;
	mProgress = 0.0;
	emit stateChanged();

	mReader->replace([=](const CatalogReader::Reading &reading) {
		const QString				language   = Tags::audioLanguage();
		const NaturalOrder			natural;
		const bool					some	   = !filter.text.isEmpty() || filter.from.isValid() || filter.to.isValid();
		QHash<DataBase::Id, QString> folders;		// empty: not to be looked at
		const auto					folderOf = [&](DataBase::Id id) {
			auto folder = folders.constFind(id);
			// one that is not in the tree yet comes the next time
			if(folder == folders.constEnd()) folder = folders.insert(id, choice.takes(*tree, id) ? tree->path(id, "/") : QString());
			return *folder;
		};
		QHash<DataBase::Id, bool>	numbered;		// folders with 101.mkv, 102.mkv ...
		QList<DataBase::Id>			candidates;
		QList<Item>					items;
		QList<Duplicates::Film>		films;
		QSet<DataBase::Id>			wanted;
		EntrySearch					search;
		QSqlQuery					query = reading.db.newQuery(), names = reading.db.newQuery();
		QElapsedTimer				timer;
		timer.start();

		// SQLite sorts out all that have no partner, so there is no need to load them
		query.setForwardOnly(true);
		const QString kinds = photos ? "generictype IN (1, 2)" : "generictype = 3";
		QStringList	  statements = {QString("SELECT e.id FROM (SELECT filesize, fingerprint FROM Entry WHERE %1 AND length(fingerprint) > 0 GROUP BY filesize, fingerprint HAVING count(*) > 1) s "
										   "JOIN Entry e ON e.%1 AND e.filesize = s.filesize AND e.fingerprint = s.fingerprint").arg(kinds)};
		if(!photos) {
			statements << "SELECT entry FROM Film WHERE key <> '' AND key IN (SELECT key FROM Film GROUP BY key HAVING count(*) > 1)"
					   << "SELECT id FROM Entry WHERE generictype = 3 AND NOT EXISTS (SELECT 1 FROM Film WHERE entry = Entry.id)";
		}
		for(const QString &sql : std::as_const(statements)) {
			if(reading.isStopped() || !query.exec(sql)) return false;
			while(query.next()) candidates << query.value(0).toLongLong();
			if(query.lastError().isValid()) return false;
			query.finish();
		}
		if(choice.similar && !photos) {
			// for this all titles are needed, but only for a moment
			QHash<QString, QList<DataBase::Id>> titles;
			if(!query.exec("SELECT f.entry, f.key, e.folder FROM Film f JOIN Entry e ON e.id = f.entry WHERE f.key <> ''")) return false;
			while(query.next()) {
				if(reading.isStopped()) return false;
				if(!folderOf(query.value(2).toLongLong()).isEmpty()) titles[query.value(1).toString()] << query.value(0).toLongLong();
			}
			if(query.lastError().isValid()) return false;
			query.finish();
			const QSet<QString> alike = Duplicates::alike(titles.keys(), [&reading] { return reading.isStopped(); });
			for(const QString &title : alike) candidates << titles.value(title);
		}
		std::sort(candidates.begin(), candidates.end());
		candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());

		search.setFilter(filter, pattern);
		const int first = 22;		// behind the columns of matches()
		if(!query.prepare(QString(Columns) + TextColumns + ", " + FilmRecord::Columns + ", e.fingerprint" + Tables + "WHERE e.id = ? AND e." + kinds)) return false;
		if(!names.prepare("SELECT sum(CASE WHEN length(f.key) BETWEEN 1 AND 3 AND f.key NOT GLOB '*[^0-9]*' THEN 1 ELSE -1 END) FROM Entry e JOIN Film f ON f.entry = e.id WHERE e.folder = ?")) return false;
		for(qsizetype i = 0; (i < candidates.size()) && !search.tooComplex; i++) {
			if(reading.isStopped()) return false;
			query.bindValue(0, candidates.at(i));
			if(!query.exec()) return false;
			if(!query.next()) continue;
			const DataBase::Id place  = query.value(1).toLongLong();
			const QString	   folder = folderOf(place);
			if(folder.isEmpty()) continue;

			const Item		 item = search.item(query);
			Duplicates::Film film;
			film.name		 = item.name;
			film.folder		 = folder;
			if(!photos) film.title = FilmRecord::read(query, first, item.name, reading.db.getSettings()->naming());
			film.fingerprint = query.value(first + FilmRecord::ColumnCount).toByteArray();
			film.size		 = item.size;
			film.duration	 = item.duration;
			film.width		 = item.width;
			film.height		 = item.height;
			film.codec		 = item.codec;
			film.audio		 = Tags::audioCodec(item.audio, language);
			film.foreign	 = Tags::isForeign(item.audio, language);
			film.failed		 = (item.status == EntryRecord::ES_FAILED);
			if(film.title.isNumber()) {
				if(!numbered.contains(place)) {
					names.bindValue(0, place);
					if(!names.exec() || !names.next()) return false;
					numbered.insert(place, names.value(0).toInt() > 1);
					names.finish();
				}
				film.episode = numbered.value(place);
			}
			if(some && search.matches(reading.db, item, query)) wanted << item.id;
			items << item;
			films << film;
			query.finish();
			if(timer.elapsed() < NextBatch) continue;
			timer.restart();
			reading.deliver([this, number, progress = 0.9 * i / candidates.size()] {
				if(number != mNumber) return;
				mProgress = progress;
				emit stateChanged();
			});
		}

		QList<Item> result;
		Hits		hits;
		bool		more = false;
		if(!search.tooComplex) {
			QList<FilmRecord::Pair> apart;
			if(!FilmRecord::loadApart(&reading.db, apart)) return false;
			QHash<DataBase::Id, qsizetype> places;
			for(const auto &pair : std::as_const(apart)) for(DataBase::Id id : {pair.first, pair.second}) places.insert(id, -1);
			for(qsizetype i = 0; !places.isEmpty() && (i < items.size()); i++) if(places.contains(items.at(i).id)) places[items.at(i).id] = i;
			Duplicates::Pairs different;
			for(const auto &pair : std::as_const(apart)) if((places.value(pair.first) >= 0) && (places.value(pair.second) >= 0)) different << std::pair(places.value(pair.first), places.value(pair.second));

			const QList<Duplicates::Group> groups = Duplicates::find(films, choice.similar, choice.apart ? Duplicates::Pairs() : different, [&reading] { return reading.isStopped(); });
			if(reading.isStopped()) return false;
			QHash<qsizetype, QList<qsizetype>> opposed;		// only if they are shown together all the same
			if(choice.apart) for(const auto &pair : std::as_const(different)) {
				opposed[pair.first] << pair.second;
				opposed[pair.second] << pair.first;
			}
			int number = 0;
			for(const Duplicates::Group &group : groups) {
				if(some && std::none_of(group.copies.cbegin(), group.copies.cend(), [&](const Duplicates::Copy &copy) { return wanted.contains(items.at(copy.film).id); })) continue;
				for(const Duplicates::Copy &copy : group.copies) hits[items.at(copy.film).folder]++;
				if(!below.isEmpty() && std::none_of(group.copies.cbegin(), group.copies.cend(), [&](const Duplicates::Copy &copy) { return below.contains(items.at(copy.film).folder); })) continue;
				more = more || (!result.isEmpty() && (result.size() + group.copies.size() > room));
				if(more) continue;
				number++;
				QSet<qsizetype> members;
				if(!opposed.isEmpty()) for(const Duplicates::Copy &copy : group.copies) members << copy.film;
				for(const Duplicates::Copy &copy : group.copies) {
					Item item  = items.at(copy.film);
					item.key   = natural.key(item.name);
					item.group = number;
					item.level = copy.level;
					item.unsure = copy.unsure;
					item.best  = (copy.film == group.copies.constFirst().film);
					const QList<qsizetype> others = opposed.value(copy.film);
					item.apart = std::any_of(others.cbegin(), others.cend(), [&members](qsizetype other) { return members.contains(other); });
					if(item.apart && !item.best) item.level = Duplicates::Possible;
					result << item;
				}
			}
		}
		sortItems(result, key, order, together);
		reading.deliver([=, hard = search.tooComplex] {
			if(number != mNumber) return;
			mTooComplex = hard;
			mProgress	= 1.0;
			mHasMore	= more;
			mRestart	= false;
			if(hits != mHits) {
				mHits = hits;
				emit hitsChanged();
			}
			receive(result, true, true, quietly, (key == mSortKey) && (order == mSortOrder) && (together == mTogether));
		});
		return true;
	}, [this, number] {
		if(number != mNumber) return;
		mBusy	 = false;
		mRestart = true;
		if(mStale) replaceItems({});
		emit stateChanged();
		emit failed();
	});
}

// Folders instead of files. "find" collects them, with their groups and what is missing.
void EntryModel::startFolders(bool quietly, const std::function<bool(const CatalogReader::Reading &, const std::function<void(double)> &, QList<Item> &)> &find)
{
	const quint64		number	 = ++mNumber;
	const auto			tree	 = mTree;
	const auto			below	 = mSearch->below;
	const Filter		filter	 = mFilter;
	const auto			pattern	 = mPattern;
	const SortKey		key		 = mSortKey;
	const Qt::SortOrder order	 = mSortOrder;
	const bool			together = mTogether;
	const DataBase::Id	inside	 = mFolder;

	mBusy	  = true;
	mHasMore  = false;
	mProgress = 0.0;
	emit stateChanged();

	mReader->replace([=](const CatalogReader::Reading &reading) {
		const auto progress = [this, &reading, number](double done) {
			reading.deliver([this, number, done] {
				if(number != mNumber) return;
				mProgress = done;
				emit stateChanged();
			});
		};
		QList<Item> all;
		if(!find(reading, progress, all) || reading.isStopped()) return false;

		// always whole groups, if one of them is searched
		const auto matches = [&](const Item &item) {
			const QDate date = QDateTime::fromSecsSinceEpoch(item.time).date();
			if((filter.from.isValid() && (date < filter.from)) || (filter.to.isValid() && (date > filter.to))) return false;
			const QString name = item.name.normalized(QString::NormalizationForm_C);
			return filter.text.isEmpty() || (filter.regex ? pattern.match(name).hasMatch() : name.contains(filter.text, Qt::CaseInsensitive));
		};
		QSet<DataBase::Id> above;		// the folder that is shown may be in one of them
		for(int node = tree->find(inside); (node > 0) && (above.size() < 1000); node = tree->nodes().at(node).parent) above << tree->nodes().at(node).id;
		QSet<int>	searched, here;
		Hits		hits;
		QList<Item> result;
		for(const Item &item : std::as_const(all)) {
			if(matches(item)) searched << item.group;
			if(below.isEmpty() || below.contains(item.id) || above.contains(item.id)) here << item.group;
		}
		for(Item &item : all) {
			if(!searched.contains(item.group)) continue;
			hits[item.id]++;
			if(here.contains(item.group)) result << item;
		}
		sortItems(result, key, order, together);
		reading.deliver([=] {
			if(number != mNumber) return;
			mProgress = 1.0;
			mRestart  = false;
			if(hits != mHits) {
				mHits = hits;
				emit hitsChanged();
			}
			receive(result, true, true, quietly, (key == mSortKey) && (order == mSortOrder) && (together == mTogether));
		});
		return true;
	}, [this, number] {
		if(number != mNumber) return;
		mBusy	 = false;
		mRestart = true;
		if(mStale) replaceItems({});
		emit stateChanged();
		emit failed();
	});
}

// Compares the names of all series first, that needs only the tree. Only those that are there
// more than once are read then.
void EntryModel::startSeries(bool quietly)
{
	startFolders(quietly, [tree = mTree, choice = mChoice](const CatalogReader::Reading &reading, const std::function<void(double)> &progress, QList<Item> &result) {
		const auto			stopped = [&reading] { return reading.isStopped(); };
		const auto		   &nodes	= tree->nodes();
		QList<Series::Show> shows;
		QList<int>			places;		// of them, in the tree
		QList<Item>			items;		// as "read"

		for(int root : choice.series(*tree)) {
			for(int node : nodes.at(root).children) {
				Series::Show show;
				show.name  = nodes.at(node).name;
				show.title = Series::titleOf(show.name);
				shows << show;
				places << node;
			}
		}
		QList<qsizetype> chosen;
		const QList<QList<Series::Copy>> names = Series::find(shows, choice.similar, stopped);
		for(const QList<Series::Copy> &copies : names) for(const Series::Copy &copy : copies) chosen << copy.show;
		if(reading.isStopped()) return false;

		const NaturalOrder	natural;
		QList<Series::Show> read;
		QSqlQuery			query = reading.db.newQuery();
		QElapsedTimer		timer;
		timer.start();
		query.setForwardOnly(true);
		if(!query.prepare("SELECT e.id, e.filename, e.filesize, e.mtime, e.status, d.duration, d.width, d.height, d.codec FROM Entry e LEFT JOIN Detail d ON d.entry = e.id WHERE e.folder = ? AND e.generictype = 3")) return false;
		for(qsizetype i = 0; i < chosen.size(); i++) {
			struct Picture {
				qint64	size  = 0;
				int		width = 0, height = 0;
				QString codec;
			};
			Series::Show   show = shows.at(chosen.at(i));
			const int	   node = places.at(chosen.at(i));
			QList<Picture> pictures;
			QString		   first;
			Item		   item;
			item.id = item.folder = nodes.at(node).id;
			item.name		= show.name;
			item.isFolder	= true;
			item.folderType = nodes.at(node).type;
			item.key		= natural.key(item.name);
			item.marks		= show.title.marks;

			QList<std::pair<int, int>> open = {{node, -1}};		// with the season they belong to
			while(!open.isEmpty()) {
				if(reading.isStopped()) return false;
				const auto [folder, season] = open.takeFirst();
				for(int child : nodes.at(folder).children) {
					const int own = Series::seasonOf(nodes.at(child).name);
					open << std::pair(child, (own >= 0) ? own : season);
				}
				query.bindValue(0, nodes.at(folder).id);
				if(!query.exec()) return false;
				while(query.next()) {
					const QString	 name	  = query.value(1).toString();
					const QList<int> episodes = Series::episodesOf(name, season);
					show.files++;
					if(!episodes.isEmpty()) show.numbered++;
					for(int episode : episodes) show.episodes << episode;
					show.size	  += query.value(2).toLongLong();
					item.time	   = qMax(item.time, query.value(3).toLongLong());
					item.duration += query.value(5).toLongLong();
					const int width = query.value(6).toInt(), height = query.value(7).toInt();
					if(width > 0) pictures << Picture{static_cast<qint64>(width) * height, width, height, query.value(8).toString()};
					if((query.value(4).toInt() == EntryRecord::ES_OK) && (first.isEmpty() || (name < first))) {
						first	   = name;
						item.cover = query.value(0).toLongLong();
					}
				}
				if(query.lastError().isValid()) return false;
				query.finish();
			}
			if(show.files == 0) continue;
			if(!pictures.isEmpty()) {		// one in the middle stands for all
				std::sort(pictures.begin(), pictures.end(), [](const Picture &a, const Picture &b) { return a.size < b.size; });
				const Picture &middle = pictures.at(pictures.size() / 2);
				item.width	= show.width  = middle.width;
				item.height = show.height = middle.height;
				item.codec	= show.codec  = middle.codec;
			}
			item.files = show.files;
			item.size  = show.size;
			items << item;
			read << show;
			if(timer.elapsed() < NextBatch) continue;
			timer.restart();
			progress(static_cast<double>(i) / chosen.size());
		}

		const QList<QList<Series::Copy>> groups = Series::find(read, choice.similar, stopped);
		int								 group	= 0;
		for(const QList<Series::Copy> &copies : groups) {
			group++;
			for(const Series::Copy &copy : copies) {
				Item item  = items.at(copy.show);
				item.group = group;
				item.level = copy.level;
				item.best  = (copy.show == copies.constFirst().show);
				for(int episode : copy.missing) item.missing << Series::nameOf(episode);
				result << item;
			}
		}
		return true;
	});
}

// What the files say about their album tells which folders may be the same, if they are not
// encrypted. The tracks are read only of those.
void EntryModel::startAlbums(bool quietly)
{
	startFolders(quietly, [tree = mTree, choice = mChoice](const CatalogReader::Reading &reading, const std::function<void(double)> &progress, QList<Item> &result) {
		struct Place {
			int			node = 0;
			QStringList albums, artists;
			QList<int>	folders;		// itself and its discs
		};
		const auto		 stopped = [&reading] { return reading.isStopped(); };
		const auto		&nodes	 = tree->nodes();
		QHash<int, Place> places;
		QSqlQuery		  query = reading.db.newQuery();

		query.setForwardOnly(true);
		if(!query.exec("SELECT e.folder, min(coalesce(d.album, '')), max(coalesce(d.album, '')), min(coalesce(d.author, '')), max(coalesce(d.author, '')) "
					   "FROM Entry e LEFT JOIN Detail d ON d.entry = e.id WHERE e.generictype = 4 GROUP BY e.folder")) return false;
		while(query.next()) {
			if(reading.isStopped()) return false;
			const DataBase::Id folder = query.value(0).toLongLong();
			const int		   own	  = tree->find(folder);
			if((own < 0) || !choice.takes(*tree, folder)) continue;		// one that is not in the tree yet comes the next time
			int node = own;
			if((nodes.at(own).parent > 0) && Albums::isDisc(nodes.at(own).name)) node = nodes.at(own).parent;
			Place &place = places[node];
			place.node = node;
			place.folders << own;
			place.albums << query.value(1).toString() << query.value(2).toString();
			place.artists << query.value(3).toString() << query.value(4).toString();
		}
		if(query.lastError().isValid()) return false;
		query.finish();

		QList<Place>		 found = places.values();
		QList<Albums::Album> albums;
		std::sort(found.begin(), found.end(), [](const Place &a, const Place &b) { return a.node < b.node; });
		places.clear();
		const auto one = [](QStringList names) {
			names.removeDuplicates();
			return (names.size() == 1) ? names.constFirst() : QString();
		};
		for(const Place &place : std::as_const(found)) {
			// "Best of (CD 1)" and "Best of (CD 2)"
			QStringList names = place.albums;
			if(place.folders.size() > 1) for(QString &name : names) name = name.isEmpty() ? QString() : Albums::named(QString(), name, QString()).key;
			albums << Albums::named(nodes.at(place.node).name, one(names), one(place.artists));
		}
		QList<qsizetype> chosen;
		const QList<QList<Albums::Copy>> names = Albums::find(albums, stopped);
		for(const QList<Albums::Copy> &copies : names) for(const Albums::Copy &copy : copies) chosen << copy.album;
		if(reading.isStopped()) return false;

		const NaturalOrder	 natural;
		QList<Item>			 items;		// as "read"
		QList<Albums::Album> read;
		QElapsedTimer		 timer;
		timer.start();
		if(!query.prepare("SELECT e.id, e.filename, e.filesize, e.mtime, e.status, d.duration, d.codec, d.bitrate, d.title, d.cover FROM Entry e LEFT JOIN Detail d ON d.entry = e.id WHERE e.folder = ? AND e.generictype = 4")) return false;
		for(qsizetype i = 0; i < chosen.size(); i++) {
			const Place		  &place = found.at(chosen.at(i));
			Albums::Album	   album = albums.at(chosen.at(i));
			QMap<QString, int> codecs;
			QString			   first;
			qint64			   rates = 0;
			Item			   item;
			item.id = item.folder = nodes.at(place.node).id;
			item.name		= nodes.at(place.node).name;
			item.isFolder	= true;
			item.folderType = nodes.at(place.node).type;
			item.type		= FileType::GT_AUDIO;
			item.key		= natural.key(item.name);
			for(int folder : place.folders) {
				if(reading.isStopped()) return false;
				query.bindValue(0, nodes.at(folder).id);
				if(!query.exec()) return false;
				while(query.next()) {
					const QString name = query.value(1).toString();
					album.files++;
					album.size += query.value(2).toLongLong();
					album.tracks << Albums::track(name, query.value(8).toString(), query.value(5).toLongLong());
					rates		  += query.value(7).toInt();
					item.time	   = qMax(item.time, query.value(3).toLongLong());
					item.duration += query.value(5).toLongLong();
					if(!query.isNull(6)) codecs[query.value(6).toString()]++;
					if((query.value(4).toInt() == EntryRecord::ES_OK) && (first.isEmpty() || (name < first))) {
						first	   = name;
						item.cover = (query.value(9).toLongLong() != 0) ? query.value(9).toLongLong() : query.value(0).toLongLong();
					}
				}
				if(query.lastError().isValid()) return false;
				query.finish();
			}
			if(album.files == 0) continue;
			for(auto it = codecs.cbegin(); it != codecs.cend(); ++it) if(item.codec.isEmpty() || (it.value() > codecs.value(item.codec))) item.codec = it.key();
			album.lossless = Albums::isLossless(item.codec);
			album.bitRate  = static_cast<int>(rates / album.files);
			item.files	   = album.files;
			item.size	   = album.size;
			items << item;
			read << album;
			if(timer.elapsed() < NextBatch) continue;
			timer.restart();
			progress(static_cast<double>(i) / chosen.size());
		}
		const QList<QList<Albums::Copy>> groups = Albums::find(read, stopped);
		int								 group	= 0;
		for(const QList<Albums::Copy> &copies : groups) {
			group++;
			for(const Albums::Copy &copy : copies) {
				Item item	 = items.at(copy.album);
				item.group	 = group;
				item.level	 = copy.level;
				item.best	 = (copy.album == copies.constFirst().album);
				item.missing = copy.missing;
				result << item;
			}
		}
		return true;
	});
}

EntryModel::DuplicateSum EntryModel::duplicateSum() const
{
	DuplicateSum result;

	for(const Item &item : mItems) {
		if(item.group == 0) continue;
		if(item.best) result.groups++;
		else		  result.spare += item.size;
	}
	return result;
}

QList<CopyCheck::File> EntryModel::copies(const QSet<DataBase::Id> &files) const
{
	QSet<int>			   groups;
	QList<CopyCheck::File> result;

	for(const Item &item : mItems) if((item.group != 0) && files.contains(item.id)) groups << item.group;
	for(const Item &item : mItems) if((item.group != 0) && groups.contains(item.group)) result << CopyCheck::File{item.ref(), item.group, files.contains(item.id), item.apart};
	return result;
}

QList<std::pair<EntryRef, EntryRef>> EntryModel::pairs(const QSet<DataBase::Id> &files, bool together) const
{
	QMap<int, std::pair<QList<EntryRef>, QList<EntryRef>>> groups;		// chosen ones and the rest
	QList<std::pair<EntryRef, EntryRef>>				   result;

	for(const Item &item : mItems) if(item.group != 0) (files.contains(item.id) ? groups[item.group].first : groups[item.group].second) << item.ref();
	for(const auto &[chosen, rest] : std::as_const(groups)) {
		for(qsizetype i = 0; i < chosen.size(); i++) {
			if(rest.isEmpty() || (together && (chosen.size() > 1))) for(qsizetype k = i + 1; k < chosen.size(); k++) result << std::pair(chosen.at(i), chosen.at(k));
			else			   for(const EntryRef &other : rest) result << std::pair(chosen.at(i), other);
		}
	}
	return result;
}

QList<int> EntryModel::surplus(const QSet<int> &groups) const
{
	QList<int> result;

	for(int row = mFolderCount; row < mItems.size(); row++) {
		const Item &item = mItems.at(row);
		if((item.group != 0) && !item.best && !item.unsure && (item.level != Duplicates::Possible) && (groups.isEmpty() || groups.contains(item.group))) result << row;
	}
	return result;
}

void EntryModel::setOffline(const QSet<DataBase::Id> &media)
{
	if(mOffline == media) return;
	mOffline = media;
	if(!mItems.isEmpty()) emit dataChanged(index(0), index(static_cast<int>(mItems.size()) - 1), {OfflineRole});
}

void EntryModel::replaceItems(const QList<Item> &items)
{
	beginResetModel();
	mItems		 = items;
	mFolderCount = static_cast<int>(std::count_if(mItems.cbegin(), mItems.cend(), [](const Item &item) { return item.isFolder; }));
	mRows.clear();
	mWanted.clear();
	mLater.clear();
	mStale	= false;
	mSorted = true;
	endResetModel();
}

void EntryModel::receive(QList<Item> items, bool first, bool finished, bool quietly, bool sorted)
{
	if(first) {
		if(!sorted) sortItems(items, mSortKey, mSortOrder, mTogether);
		if(quietly && !mSorted && isSearch() && !isFolders()) {
			// Somebody looks at hits in the order they were found: it stays, new ones follow
			QList<Item> known, added;
			for(const Item &item : std::as_const(items)) ((rowOf(item.id) >= 0) ? known : added) << item;
			std::sort(known.begin(), known.end(), [this](const Item &a, const Item &b) { return rowOf(a.id) < rowOf(b.id); });
			replaceItems(known + added);
			mSorted = false;
		} else {
			replaceItems(folders() + items);
		}
	} else if(!items.isEmpty()) {
		beginInsertRows(QModelIndex(), static_cast<int>(mItems.size()), static_cast<int>(mItems.size() + items.size() - 1));
		mItems += items;
		mRows.clear();
		mSorted = false;
		endInsertRows();
	}
	mBusy = !finished;
	emit stateChanged();
	if(finished) emit loaded(quietly);
}

void EntryModel::setSorting(SortKey key, Qt::SortOrder order)
{
	mSortKey   = key;
	mSortOrder = order;
	sort();
}

void EntryModel::setTogether(bool together)
{
	if(mTogether == together) return;
	mTogether = together;
	if(isGrouped()) sort();
}

void EntryModel::sort()
{
	const int	from  = isFolders() ? 0 : mFolderCount;		// folders stay in the order of the tree
	QList<Item> files = mItems.mid(from);
	const bool	stale = mStale;

	sortItems(files, mSortKey, mSortOrder, mTogether);
	replaceItems(mItems.mid(0, from) + files);
	mStale = stale;
	emit stateChanged();
}

void EntryModel::refresh(int first, int last)
{
	QList<DataBase::Id> files;

	for(int row = qMax(0, first); (row <= last) && (row < mItems.size()); row++) if(mItems.at(row).isWaiting()) files << mItems.at(row).id;
	if(files.isEmpty() || (mReader == nullptr)) return;

	mReader->add([this, files](const CatalogReader::Reading &reading) {
		const NaturalOrder natural;
		EntrySearch search;
		QList<Item> items;
		QSqlQuery	query = reading.db.newQuery();
		query.prepare(QString(Columns) + Tables + "WHERE e.id = ?");
		for(DataBase::Id file : files) {
			query.bindValue(0, file);
			if(!query.exec()) return false;
			if(query.next()) {
				items << search.item(query);
				items.last().key = natural.key(items.constLast().name);
			}
		}
		reading.deliver([this, items] {
			for(const Item &item : items) {
				const int row = rowOf(item.id);
				if((row < 0) || (stamp(mItems.at(row)) == stamp(item))) continue;
				Item &shown = mItems[row];
				const Item before = shown;
				shown = item;
				shown.group	 = before.group;
				shown.level	 = before.level;
				shown.best	 = before.best;
				shown.apart	 = before.apart;
				shown.unsure = before.unsure;
				shown.shaded = before.shaded;
				emit dataChanged(index(row), index(row));
				emit itemRefreshed(item.id);
			}
		});
		return true;
	});
}

// Another thumbnail for this file: ask the catalog again
void EntryModel::thumbChanged(DataBase::Id id)
{
	const int row = rowOf(id);

	mThumbs.remove(id);
	if(row >= 0) emit dataChanged(index(row), index(row), {Qt::DecorationRole});
	// a series has the picture of one of its files
	for(int i = 0; isFolders() && (i < mItems.size()); i++) {
		if(mItems.at(i).cover != id) continue;
		mThumbs.remove(-mItems.at(i).id);
		emit dataChanged(index(i), index(i), {Qt::DecorationRole});
	}
}

int EntryModel::rowOf(DataBase::Id file) const
{
	if(mRows.isEmpty()) {
		mRows.reserve(fileCount());
		for(int row = mFolderCount; row < mItems.size(); row++) mRows.insert(mItems.at(row).id, row);
	}
	return mRows.value(file, -1);
}

int EntryModel::rowOfFolder(DataBase::Id folder) const
{
	for(int row = 0; row < mFolderCount; row++) if(mItems.at(row).id == folder) return row;
	return -1;
}

size_t EntryModel::stamp(const Item &item)
{
	return qHashMulti(0, item.name, item.size, item.time, static_cast<int>(item.status), item.cover);
}

int EntryModel::rowCount(const QModelIndex &parent) const
{
	return parent.isValid() ? 0 : static_cast<int>(mItems.size());
}

QVariant EntryModel::data(const QModelIndex &index, int role) const
{
	if(!index.isValid() || (index.row() >= mItems.size())) return QVariant();

	const Item &entry = item(index.row());

	switch(role) {
		case Qt::DisplayRole:
			return entry.name;
		case Qt::ToolTipRole: {
			// a name may look like HTML
			const QString path = isSearch() ? mTree->path(entry.folder) : QString();
			const QString note = entry.apart ? tr("Marked as no duplicate") : entry.best ? tr("Probably the best copy") : (entry.level == Duplicates::Possible) ? (entry.isFolder ? ((entry.type == FileType::GT_AUDIO) ? tr("Perhaps another album") : tr("Perhaps another series")) : tr("Perhaps another film or another version")) : QString();
			QString		  lacks;
			if(!entry.missing.isEmpty()) {
				const int	most = 12;
				lacks = tr("Only other copies have: %1").arg(entry.missing.mid(0, most).join(", ")) + ((entry.missing.size() > most) ? QString(" ...") : QString());
			}
			const QString away = data(index, OfflineRole).toBool() ? tr("The medium is not connected") : QString();
			return "<span>" + entry.name.toHtmlEscaped() + (path.isEmpty() ? QString() : "<br>" + path.toHtmlEscaped()) + (note.isEmpty() ? QString() : "<br><i>" + note.toHtmlEscaped() + "</i>") + (lacks.isEmpty() ? QString() : "<br>" + lacks.toHtmlEscaped()) + (away.isEmpty() ? QString() : "<br><i>" + away.toHtmlEscaped() + "</i>") + "</span>";
		}
		case ItemRole:
			return QVariant::fromValue(entry);
		case OfflineRole:
			return (entry.group != 0) && mOffline.contains(mTree->medium(entry.folder));
		case PathRole:
			return isSearch() ? mTree->path(entry.folder) : QString();
		case Qt::DecorationRole: {
			// these have none
			if(entry.isFolder ? (entry.cover == 0) : ((entry.type == FileType::GT_UNKNOWN) || (entry.status == EntryRecord::ES_PENDING))) return QPixmap();
			const DataBase::Id place = entry.isFolder ? -entry.id : entry.id;		// folders have numbers of their own
			const size_t now   = stamp(entry);
			const Thumb *thumb = mThumbs.object(place);
			if((thumb != nullptr) && (thumb->stamp == now)) return thumb->picture;
			if(mThumbReader != nullptr) {
				mWanted.append({place, entry.source(), now});
				if(!mThumbTimer->isActive()) mThumbTimer->start();
			}
			return QPixmap();
		}
		default:
			return QVariant();
	}
}

void EntryModel::retryThumbs()
{
	if(!mAsked.isEmpty()) loadThumbs();
}

// What was painted last comes first
void EntryModel::loadThumbs()
{
	QList<Wanted>	   wanted, later;
	QSet<DataBase::Id> seen;

	for(const QList<Wanted> &list : {mWanted, mAsked, mLater}) {
		for(const Wanted &one : list) {
			if(seen.contains(one.file) || (later.size() >= LaterThumbs)) continue;
			seen << one.file;
			((wanted.size() < MostThumbs) ? wanted : later) << one;
		}
	}
	mWanted.clear();
	mAsked = wanted;
	mLater = later;
	if(wanted.isEmpty() || (mThumbReader == nullptr)) return;

	const auto next = std::make_shared<qsizetype>(0);
	mThumbReader->replace([this, wanted, next](const CatalogReader::Reading &reading) {
		QList<QImage> pictures;
		QElapsedTimer timer;
		QSqlQuery	  query = reading.db.newQuery();
		const auto	  send	= [&] {
			timer.restart();
			if(pictures.isEmpty()) return;
			reading.deliver([this, pictures] {
				mThumbFailures = 0;
				// they are read in this order
				for(const QImage &picture : pictures) {
					if(mAsked.isEmpty()) break;
					const Wanted one = mAsked.takeFirst();
					mThumbs.insert(one.file, new Thumb{QPixmap::fromImage(picture), one.stamp}, 1 + picture.width() * picture.height() / 256);
					const int row = (one.file < 0) ? rowOfFolder(-one.file) : rowOf(one.file);
					if(row >= 0) emit dataChanged(index(row), index(row), {Qt::DecorationRole});
				}
				if(mAsked.isEmpty() && !mLater.isEmpty() && !mThumbTimer->isActive()) mThumbTimer->start();
			});
			pictures.clear();
		};

		timer.start();
		query.prepare("SELECT image, position FROM Preview WHERE entry = ? AND kind = 0 LIMIT 1");
		while((*next < wanted.size()) && !reading.isStopped()) {
			const DataBase::Id source = wanted.at(*next).source;
			query.bindValue(0, source);
			if(!query.exec()) {
				send();
				return false;
			}
			QImage image;
			if(query.next()) image.loadFromData(ThumbnailRecord::jpeg(&reading.db, source, MediaPreview::Thumb, query.value(1).toInt(), query.value(0).toByteArray()));
			query.finish();
			pictures << image;
			(*next)++;
			if(timer.elapsed() >= 40) send();
		}
		send();
		return true;
	}, [this] {
		// one that can never be read must not hold up the others
		if((++mThumbFailures > 2) && !mAsked.isEmpty()) {
			const Wanted one = mAsked.takeFirst();
			mThumbs.insert(one.file, new Thumb{QPixmap(), one.stamp}, 1);
			mThumbFailures = 0;
		}
		emit failed();
	});
}
