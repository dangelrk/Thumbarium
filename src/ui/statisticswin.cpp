// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "statisticswin.h"

#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMap>
#include <QProgressBar>
#include <QScrollBar>
#include <QSqlError>
#include <QTabWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

// Sorts numbers by value, not by their text
class NumberItem : public QTreeWidgetItem
{
	public:
		using QTreeWidgetItem::QTreeWidgetItem;

		bool operator<(const QTreeWidgetItem &other) const override
		{
			const int column = (treeWidget() != nullptr) ? treeWidget()->sortColumn() : 0;
			if(column == 0) return text(0).localeAwareCompare(other.text(0)) < 0;
			return data(column, Qt::UserRole).toLongLong() < other.data(column, Qt::UserRole).toLongLong();
		}
};

static QString playingTime(qint64 ms)
{
	const qint64 minutes = ms / 60000;

	if(ms <= 0)		 return QString();
	if(minutes < 60) return StatisticsWin::tr("%1 min").arg(qMax<qint64>(1, minutes));
	return StatisticsWin::tr("%1 h %2 min").arg(QLocale().toString(minutes / 60)).arg(minutes % 60);
}

// In portions, so that a scan can write in between
StatisticsWin::Data StatisticsWin::collect(DataBase *db, DataBase::Id medium, const Step &step)
{
	const DataBase::Id			   page = 20000;
	Data						   data;
	data.fileSize = QFileInfo(db->file()).size();
	QSqlQuery					   query = db->newQuery();
	QMap<qint64, Row>			   media;
	QMap<QString, Row>			   types, codecs, resolutions;
	QHash<DataBase::Id, DataBase::Id> parents, mediumOf;		// folders

	query.setForwardOnly(true);
	if(!query.exec("SELECT id, parent, CASE WHEN parent IS NULL OR parent = 0 THEN name END FROM Folder")) return data;
	while(query.next()) {
		const DataBase::Id id = query.value(0).toLongLong(), parent = query.value(1).toLongLong();
		parents.insert(id, parent);
		if((parent == 0) && ((medium == FolderRecord::TopLevel) || (id == medium))) media[id].name = query.value(2).toString();
	}
	if(query.lastError().isValid()) return data;
	for(auto it = parents.cbegin(); it != parents.cend(); ++it) {
		DataBase::Id top = it.key();
		for(int depth = 0; (parents.value(top) != 0) && (depth < 1000); depth++) top = parents.value(top);
		if(media.contains(top)) mediumOf.insert(it.key(), top);
	}
	data.media	 = media.size();
	data.folders = mediumOf.size() - data.media;

	if(!query.exec("SELECT max(id) FROM Entry") || !query.next()) return data;
	const DataBase::Id highest = query.value(0).toLongLong();
	query.finish();

	const auto fillRows = [&] {
		data.perMedium	   = media.values();
		data.perType	   = types.values();
		data.perCodec	   = codecs.values();
		data.perResolution = resolutions.values();
	};
	QSqlQuery previews = db->newQuery();
	previews.setForwardOnly(true);
	// an index has the length of the pictures
	previews.prepare("SELECT entry, count(*), sum(length(image)) FROM Preview WHERE entry > ? AND entry <= ? GROUP BY entry");
	query.prepare("SELECT e.id, e.folder, e.filename, e.generictype, e.filesize, e.status, d.duration, d.width, d.height, d.codec "
				  "FROM Entry e LEFT JOIN Detail d ON d.entry = e.id WHERE e.id > ? AND e.id <= ?");
	for(DataBase::Id last = 0; last < highest; last += page) {
		QSet<DataBase::Id> here;
		query.bindValue(0, last);
		query.bindValue(1, last + page);
		if(!query.exec()) return data;
		while(query.next()) {
			const DataBase::Id place = mediumOf.value(query.value(1).toLongLong());
			if(place == 0) continue;
			EntryModel::Item item;
			here << query.value(0).toLongLong();
			item.name	  = query.value(2).toString();
			item.type	  = static_cast<FileType::Generic>(query.value(3).toInt());
			item.size	  = query.value(4).toLongLong();
			item.duration = query.value(6).toLongLong();
			item.width	  = query.value(7).toInt();
			item.height	  = query.value(8).toInt();
			item.codec	  = query.value(9).toString();

			data.all.add(item.size, item.duration);
			media[place].sum.add(item.size, item.duration);
			switch(item.type) {
				case FileType::GT_IMAGE:
				case FileType::GT_RAWIMAGE: data.photos.add(item.size, 0);			  break;
				case FileType::GT_VIDEO:	data.films.add(item.size, item.duration); break;
				case FileType::GT_AUDIO:	data.music.add(item.size, item.duration); break;
				case FileType::GT_DOCUMENT:
				case FileType::GT_OFFICE:
				case FileType::GT_TEXT:		data.documents.add(item.size, 0);		  break;
				case FileType::GT_COMIC:	data.comics.add(item.size, 0);			  break;
				case FileType::GT_ARCHIVE:	data.archives.add(item.size, 0);		  break;
				case FileType::GT_FONT:		data.fonts.add(item.size, 0);			  break;
				default:					data.other.add(item.size, 0);			  break;
			}

			const int status = query.value(5).toInt();
			if(status == EntryRecord::ES_FAILED)  data.unreadable++;
			else if(status != EntryRecord::ES_OK) data.pending++;

			const QList<Tag> tags = Tags::of(item);
			if((item.type != FileType::GT_UNKNOWN) && Tags::typeName(item.name).isEmpty()) {
				Row &row  = types[QString()];
				row.name  = tr("Without an ending");
				row.color = Tags::color(Tag{Tag::Type, QString()});
				row.sum.add(item.size, item.duration);
			}
			for(const Tag &tag : tags) {
				if(tag.group == Tag::Audio) continue;		// has no table
				Row &row = ((tag.group == Tag::Type) ? types : (tag.group == Tag::Codec) ? codecs : resolutions)[tag.text];
				if(row.name.isEmpty()) {
					row.name  = tag.text;
					row.color = Tags::color(tag);
				}
				row.sum.add(item.size, item.duration);
			}
		}
		if(query.lastError().isValid()) return data;
		query.finish();

		previews.bindValue(0, last);
		previews.bindValue(1, last + page);
		if(!previews.exec()) return data;
		while(previews.next()) {
			if(!here.contains(previews.value(0).toLongLong())) continue;
			data.previews	  += previews.value(1).toLongLong();
			data.previewBytes += previews.value(2).toLongLong();
		}
		if(previews.lastError().isValid()) return data;
		previews.finish();

		data.progress = qMin(1.0, static_cast<double>(last + page) / highest);
		if(step) {
			fillRows();
			if(!step(data)) return data;
		}
	}

	fillRows();
	data.progress = 1.0;
	data.ok		  = true;

	return data;
}

QTreeWidget *StatisticsWin::table(const QString &title)
{
	QTreeWidget *tree = new QTreeWidget;

	tree->setRootIsDecorated(false);
	tree->setUniformRowHeights(true);
	tree->setAlternatingRowColors(true);
	tree->setHeaderLabels({title, tr("Files"), tr("Size"), tr("Share"), tr("Playing time")});
	tree->setSortingEnabled(true);
	tree->sortByColumn(2, Qt::DescendingOrder);
	tree->header()->setStretchLastSection(false);
	tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
	tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);

	return tree;
}

// Keeps the order that was chosen and the place
void StatisticsWin::fill(QTreeWidget *tree, const QList<Row> &rows, const Sum &all)
{
	const QLocale locale;
	const int	  scrolled = tree->verticalScrollBar()->value();
	const QString current  = (tree->currentItem() != nullptr) ? tree->currentItem()->text(0) : QString();

	tree->setSortingEnabled(false);
	tree->clear();
	for(const Row &row : rows) {
		const double share = (all.size > 0) ? 100.0 * row.sum.size / all.size : 0.0;
		NumberItem	*item  = new NumberItem({row.name, locale.toString(row.sum.files), locale.formattedDataSize(row.sum.size), locale.toString(share, 'f', 1) + " %", playingTime(row.sum.duration)});
		item->setData(1, Qt::UserRole, row.sum.files);
		item->setData(2, Qt::UserRole, row.sum.size);
		item->setData(3, Qt::UserRole, row.sum.size);
		item->setData(4, Qt::UserRole, row.sum.duration);
		for(int column = 1; column <= 4; column++) item->setTextAlignment(column, Qt::AlignRight | Qt::AlignVCenter);
		if(row.color.isValid()) {
			QPixmap color(14, 14);
			color.fill(row.color);
			item->setIcon(0, color);
		}
		tree->addTopLevelItem(item);
		if(row.name == current) tree->setCurrentItem(item);
	}
	tree->setSortingEnabled(true);
	tree->verticalScrollBar()->setValue(scrolled);
}

StatisticsWin::StatisticsWin(const QString &catalog, DataBase::Id medium, const QString &name, QWidget *parent) : QDialog(parent), mReader(catalog), mMedium(medium)
{
	const bool whole = (medium == FolderRecord::TopLevel);

	setWindowTitle(tr("Statistics: %1").arg(whole ? QFileInfo(catalog).completeBaseName() : name));
	resize(620, 480);

	QWidget		*overview = new QWidget;
	QFormLayout *form	  = new QFormLayout(overview);
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	QStringList	 labels	  = {tr("Folders:"), tr("All files:"), tr("Photos:"), tr("Films:"), tr("Music:"), tr("Documents:"), tr("Comics:"), tr("Archives:"), tr("Fonts:"), tr("Other files:"), tr("Unreadable:"), tr("Not read yet:"), whole ? tr("Pictures in it:") : tr("Pictures in the catalog:")};
	if(whole) {
		labels.prepend(tr("Media:"));
		labels.insert(labels.size() - 1, tr("Size of the catalog:"));
	}
	for(const QString &label : std::as_const(labels)) {
		mValues << new QLabel;
		form->addRow(label, mValues.constLast());
	}

	mTabs = new QTabWidget;
	mTabs->addTab(overview, tr("Overview"));
	if(whole) mTabs->addTab(mMedia = table(tr("Medium")), tr("Media"));
	mTabs->addTab(mTypes = table(tr("File type")), tr("File types"));
	mTabs->addTab(mCodecs = table(tr("Codec")), tr("Codecs"));
	mTabs->addTab(mResolutions = table(tr("Resolution")), tr("Resolutions"));

	mProgress = new QProgressBar;
	mProgress->setRange(0, 1000);
	mProgress->setFormat(tr("Counting ... %p %"));
	mProblem = new QLabel(tr("The catalog cannot be read."));
	mProblem->hide();

	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
	connect(buttons, &QDialogButtonBox::rejected, this, &StatisticsWin::reject);

	QVBoxLayout *layout = new QVBoxLayout(this);
	layout->addWidget(mTabs);
	layout->addWidget(mProblem);
	layout->addWidget(mProgress);
	layout->addWidget(buttons);

	// deliver() stops with mReader, so "this" is there
	mReader.add([this, medium](const CatalogReader::Reading &reading) {
		QElapsedTimer timer;
		timer.start();
		const Data data = collect(&reading.db, medium, [&](const Data &part) {
			if(timer.elapsed() > 500) {
				timer.restart();
				reading.deliver([this, part] { showData(part); });
			}
			return !reading.isStopped();
		});
		if(data.ok) reading.deliver([this, data] { showData(data); });
		return data.ok;
	}, [this] {
		mProgress->hide();
		mProblem->show();
	});
}

void StatisticsWin::showData(const Data &data)
{
	const QLocale locale;
	const bool	  whole = (mMedium == FolderRecord::TopLevel);
	const auto	  sum	= [&locale](const Sum &value) {
		QStringList parts = {tr("%Ln file(s)", nullptr, static_cast<int>(value.files)), locale.formattedDataSize(value.size)};
		if(value.duration > 0) parts << playingTime(value.duration);
		return parts.join(", ");
	};
	QStringList values = {locale.toString(data.folders), sum(data.all), sum(data.photos), sum(data.films), sum(data.music), sum(data.documents), sum(data.comics), sum(data.archives), sum(data.fonts), sum(data.other),
						  locale.toString(data.unreadable), locale.toString(data.pending), QString("%1, %2").arg(locale.toString(data.previews), locale.formattedDataSize(data.previewBytes))};

	if(whole) {
		values.prepend(locale.toString(data.media));
		values.insert(values.size() - 1, locale.formattedDataSize(data.fileSize));
	}
	for(qsizetype i = 0; i < values.size(); i++) mValues.at(i)->setText(values.at(i));
	if(whole) fill(mMedia, data.perMedium, data.all);
	fill(mTypes, data.perType, data.all);
	fill(mCodecs, data.perCodec, data.all);
	fill(mResolutions, data.perResolution, data.films);
	mProgress->setValue(static_cast<int>(data.progress * 1000));
	mProgress->setVisible(!data.ok);
}
