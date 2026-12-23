// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "entrymodel.h"

#include "folderrecord.h"
#include "tags.h"
#include "thumbnailrecord.h"

#include <QCollator>
#include <QDateTime>
#include <QSet>
#include <QVariant>

#include <algorithm>

// Fills up numbers with zeros, so that "Bild 2" comes before "Bild 10".
// QCollator can do that as well, but not on every system and in every locale.
static QString sortText(const QString &name)
{
	const int width = 12;
	QString	  result;

	for(int i = 0; i < name.size();) {
		int end = i;
		while((end < name.size()) && (name.at(end) >= '0') && (name.at(end) <= '9')) end++;
		if(end == i) {
			result += name.at(i++).toLower();
		} else {
			result += name.mid(i, end - i).rightJustified(width, '0');
			i = end;
		}
	}

	return result;
}

EntryModel::EntryModel(QObject *parent) : QAbstractListModel(parent)
{
	mThumbs.setMaxCost(96 * 1024);		// KiB
}

EntryModel::FileTypes EntryModel::fileTypes(DataBase *db)
{
	QSet<QString> media, other;
	QSqlQuery	  query = db->newQuery();

	// rtrim() takes away everything behind the last dot
	query.setForwardOnly(true);
	query.exec("SELECT DISTINCT generictype, lower(substr(filename, length(rtrim(filename, replace(filename, '.', ''))) + 1)) FROM Entry WHERE instr(filename, '.') > 0");
	while(query.next()) {
		const QString ending = query.value(1).toString();
		const QString name	 = Tags::typeName('.' + ending);

		if(query.value(0).toInt() != FileType::GT_UNKNOWN) {
			media << name;
		} else if(!ending.isEmpty() && (ending.size() <= 10) && std::all_of(ending.cbegin(), ending.cend(), [](QChar c) { return c.isLetterOrNumber(); })) {
			other << name;		// longer ones are rather a part of the name
		}
	}
	other -= media;

	FileTypes result{media.values(), other.values()};
	result.media.sort();
	result.other.sort();
	return result;
}

void EntryModel::setDataBase(DataBase *db)
{
	beginResetModel();
	mDB		= db;
	mFolder = FolderRecord::TopLevel;
	mAll.clear();
	mVisible.clear();
	mThumbs.clear();
	endResetModel();
}

void EntryModel::setFolder(DataBase::Id folder, bool recursive)
{
	mFolder	   = folder;
	mRecursive = recursive;
	reload();
}

void EntryModel::takeFilter(const Filter &filter)
{
	mFilter		 = filter;
	// blanks count in a regular expression, but alone they are no search
	mFilter.text = ((filter.regex && !filter.text.trimmed().isEmpty()) ? filter.text : filter.text.trimmed()).normalized(QString::NormalizationForm_C);
	mPattern	 = filter.regex ? QRegularExpression(mFilter.text, QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption) : QRegularExpression();
}

QString EntryModel::filterError() const
{
	return mPattern.isValid() ? QString() : mPattern.errorString();
}

void EntryModel::setFilter(const Filter &filter)
{
	takeFilter(filter);
	apply();
}

bool EntryModel::load(DataBase::Id folder, bool recursive, const Filter &filter, bool fresh)
{
	const bool same = !fresh && (folder == mFolder) && (recursive == mRecursive);

	takeFilter(filter);
	mFolder		 = folder;
	mRecursive	 = recursive;
	if(!same) return reload();

	apply();
	return true;
}

void EntryModel::setSorting(SortKey key, Qt::SortOrder order)
{
	mSortKey   = key;
	mSortOrder = order;
	apply();
}

bool EntryModel::reload()
{
	bool ok = true;

	mAll.clear();
	mThumbs.clear();

	if((mDB != nullptr) && mDB->isOpen()) {
		static const char *columns = "SELECT e.id, e.folder, e.filename, e.generictype, e.filesize, e.mtime, e.status, d.duration, d.taken, d.width, d.height, d.codec FROM Entry e LEFT JOIN Detail d ON d.entry = e.id ";
		QSqlQuery query = mDB->newQuery();

		query.setForwardOnly(true);
		if(!mRecursive) {
			query.prepare(QString(columns) + "WHERE e.folder = ?");
			query.addBindValue(mFolder);
		} else if(mFolder == FolderRecord::TopLevel) {
			query.prepare(columns);
		} else {
			query.prepare("WITH RECURSIVE Tree (id) AS (SELECT ? UNION ALL SELECT f.id FROM Folder f JOIN Tree t ON f.parent = t.id) "
						  + QString(columns) + "WHERE e.folder IN (SELECT id FROM Tree)");
			query.addBindValue(mFolder);
		}

		QHash<QString, QString> codecs;		// a few names for thousands of files

		ok = query.exec();
		while(ok && query.next()) {
			Item item;
			item.id		  = query.value(0).toLongLong();
			item.folder	  = query.value(1).toLongLong();
			item.name	  = query.value(2).toString();
			item.type	  = static_cast<FileType::Generic>(query.value(3).toInt());
			item.size	  = query.value(4).toLongLong();
			item.time	  = query.value(5).toLongLong();
			item.status	  = static_cast<EntryRecord::Status>(query.value(6).toInt());
			item.duration = query.value(7).toLongLong();
			item.width	  = query.value(9).toInt();
			item.height	  = query.value(10).toInt();

			const QString codec = query.value(11).toString();
			item.codec = *codecs.insert(codec, codecs.value(codec, codec));

			const QDateTime taken = QDateTime::fromString(query.value(8).toString(), Qt::ISODate);
			if(taken.isValid()) item.time = taken.toSecsSinceEpoch();

			mAll.append(item);
		}
	}

	apply();

	return ok;
}

bool EntryModel::matches(const Item &item) const
{
	switch(mFilter.type) {
		case AllFiles:
			break;
		case PhotosAndFilms:
			if((item.type != FileType::GT_IMAGE) && (item.type != FileType::GT_RAWIMAGE) && (item.type != FileType::GT_VIDEO)) return false;
			break;
		case Photos:
			if((item.type != FileType::GT_IMAGE) && (item.type != FileType::GT_RAWIMAGE)) return false;
			break;
		case Films:
			if(item.type != FileType::GT_VIDEO) return false;
			break;
		case Music:
			if(item.type != FileType::GT_AUDIO) return false;
			break;
		case Documents:
			if(item.type != FileType::GT_DOCUMENT) return false;
			break;
		case Unreadable:
			if(item.status != EntryRecord::ES_FAILED) return false;
			break;
	}

	if(!mFilter.fileType.isEmpty() && (Tags::typeName(item.name) != mFilter.fileType)) return false;

	if(mFilter.from.isValid() || mFilter.to.isValid()) {
		const QDate date = QDateTime::fromSecsSinceEpoch(item.time).date();
		if((item.time == 0) || (mFilter.from.isValid() && (date < mFilter.from)) || (mFilter.to.isValid() && (date > mFilter.to))) return false;
	}

	if(mFilter.text.isEmpty()) return true;
	const QString name = item.name.normalized(QString::NormalizationForm_C);
	return mFilter.regex ? mPattern.match(name).hasMatch() : name.contains(mFilter.text, Qt::CaseInsensitive);
}

void EntryModel::apply()
{
	beginResetModel();

	mVisible.clear();
	for(int i = 0; mPattern.isValid() && (i < mAll.size()); i++) {
		if(matches(mAll.at(i))) mVisible.append(i);
	}

	// the keys save collating again and again
	QCollator collator;
	collator.setCaseSensitivity(Qt::CaseInsensitive);
	std::vector<QCollatorSortKey> names;
	names.reserve(mAll.size());
	for(const Item &item : std::as_const(mAll)) names.push_back(collator.sortKey(sortText(item.name)));

	const auto value = [this](const Item &item) -> qint64 {
		switch(mSortKey) {
			case SortDate:	   return item.time;
			case SortSize:	   return item.size;
			case SortType:	   return item.type;
			case SortDuration: return item.duration;
			default:		   return 0;
		}
	};
	std::sort(mVisible.begin(), mVisible.end(), [&](int a, int b) {
		if(mSortOrder == Qt::DescendingOrder) std::swap(a, b);
		const qint64 x = value(mAll.at(a)), y = value(mAll.at(b));
		if(x != y) return x < y;
		const int order = names[a].compare(names[b]);
		return (order != 0) ? (order < 0) : (mAll.at(a).id < mAll.at(b).id);
	});

	endResetModel();
}

// Another thumbnail for this file: ask the catalog again
void EntryModel::thumbChanged(DataBase::Id id)
{
	const int row = rowOf(id);

	mThumbs.remove(id);
	if(row >= 0) emit dataChanged(index(row), index(row), {Qt::DecorationRole});
}

int EntryModel::rowOf(DataBase::Id id) const
{
	for(int row = 0; row < mVisible.size(); row++) {
		if(item(row).id == id) return row;
	}
	return -1;
}

int EntryModel::rowCount(const QModelIndex &parent) const
{
	return parent.isValid() ? 0 : static_cast<int>(mVisible.size());
}

QVariant EntryModel::data(const QModelIndex &index, int role) const
{
	if(!index.isValid() || (index.row() >= mVisible.size())) return QVariant();

	const Item &entry = item(index.row());

	switch(role) {
		case Qt::DisplayRole:
			return entry.name;
		case Qt::ToolTipRole:
			return "<span>" + entry.name.toHtmlEscaped() + "</span>";		// a name may look like HTML
		case ItemRole:
			return QVariant::fromValue(entry);
		case Qt::DecorationRole: {
			QPixmap *thumb = mThumbs.object(entry.id);
			if(thumb == nullptr) {
				QSqlQuery query = mDB->newQuery();
				query.prepare("SELECT image, position FROM Preview WHERE entry = ? AND kind = 0 LIMIT 1");
				query.addBindValue(entry.id);

				thumb = new QPixmap;
				if(!query.exec()) {		// busy: try again next time instead of keeping an empty one
					delete thumb;
					return QPixmap();
				}
				if(query.next()) thumb->loadFromData(ThumbnailRecord::jpeg(mDB, entry.id, MediaPreview::Thumb, query.value(1).toInt(), query.value(0).toByteArray()));
				const QPixmap copy = *thumb;
				mThumbs.insert(entry.id, thumb, 1 + thumb->width() * thumb->height() / 256);
				return copy;
			}
			return *thumb;
		}
		default:
			return QVariant();
	}
}
