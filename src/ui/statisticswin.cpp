// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "statisticswin.h"

#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMap>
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

StatisticsWin::Data StatisticsWin::collect(DataBase *db, DataBase::Id medium)
{
	Data				data;
	QSqlQuery			query = db->newQuery();
	QMap<qint64, Row>	media;
	QMap<QString, Row>	types, codecs, resolutions;

	// the chosen medium or all of them, and everything below
	const QString root = (medium == FolderRecord::TopLevel) ? QString("parent IS NULL OR parent = 0") : QString("id = %1").arg(medium);
	const QString tree = "WITH RECURSIVE Tree (id, medium) AS (SELECT id, id FROM Folder WHERE " + root + " UNION ALL SELECT f.id, t.medium FROM Folder f JOIN Tree t ON f.parent = t.id) ";

	query.setForwardOnly(true);
	if(!query.exec("SELECT id, name FROM Folder WHERE " + root)) return data;
	while(query.next()) media[query.value(0).toLongLong()].name = query.value(1).toString();
	data.media = media.size();

	if(!query.exec(tree + "SELECT count(*) FROM Tree") || !query.next()) return data;
	data.folders = query.value(0).toLongLong() - data.media;

	// the length is known without loading the pictures
	if(!query.exec((medium == FolderRecord::TopLevel) ? QString("SELECT count(*), sum(length(image)) FROM Preview")
				   : tree + "SELECT count(*), sum(length(p.image)) FROM Tree t JOIN Entry e ON e.folder = t.id JOIN Preview p ON p.entry = e.id") || !query.next()) return data;
	data.previews	  = query.value(0).toLongLong();
	data.previewBytes = query.value(1).toLongLong();

	if(!query.exec(tree + "SELECT t.medium, e.filename, e.generictype, e.filesize, e.status, d.duration, d.width, d.height, d.codec "
				   "FROM Tree t JOIN Entry e ON e.folder = t.id LEFT JOIN Detail d ON d.entry = e.id")) return data;
	while(query.next()) {
		EntryModel::Item item;
		item.name	  = query.value(1).toString();
		item.type	  = static_cast<FileType::Generic>(query.value(2).toInt());
		item.size	  = query.value(3).toLongLong();
		item.duration = query.value(5).toLongLong();
		item.width	  = query.value(6).toInt();
		item.height	  = query.value(7).toInt();
		item.codec	  = query.value(8).toString();

		data.all.add(item.size, item.duration);
		media[query.value(0).toLongLong()].sum.add(item.size, item.duration);
		switch(item.type) {
			case FileType::GT_IMAGE:
			case FileType::GT_RAWIMAGE: data.photos.add(item.size, 0);			  break;
			case FileType::GT_VIDEO:	data.films.add(item.size, item.duration); break;
			case FileType::GT_AUDIO:	data.music.add(item.size, item.duration); break;
			case FileType::GT_DOCUMENT: data.documents.add(item.size, 0);		  break;
			default:					data.other.add(item.size, 0);			  break;
		}

		const int status = query.value(4).toInt();
		if(status == EntryRecord::ES_FAILED)  data.unreadable++;
		else if(status != EntryRecord::ES_OK) data.pending++;

		const QList<Tag> tags = Tags::of(item);
		for(const Tag &tag : tags) {
			Row &row = ((tag.group == Tag::Type) ? types : (tag.group == Tag::Codec) ? codecs : resolutions)[tag.text];
			if(row.name.isEmpty()) {
				row.name  = tag.text;
				row.color = Tags::color(tag);
			}
			row.sum.add(item.size, item.duration);
		}
	}

	data.perMedium	   = media.values();
	data.perType	   = types.values();
	data.perCodec	   = codecs.values();
	data.perResolution = resolutions.values();
	data.ok			   = true;

	return data;
}

QTreeWidget *StatisticsWin::table(const QString &title, const QList<Row> &rows, const Sum &all)
{
	const QLocale locale;
	QTreeWidget	 *tree = new QTreeWidget;

	tree->setRootIsDecorated(false);
	tree->setUniformRowHeights(true);
	tree->setAlternatingRowColors(true);
	tree->setHeaderLabels({title, tr("Files"), tr("Size"), tr("Share"), tr("Playing time")});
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
	}
	tree->setSortingEnabled(true);
	tree->sortByColumn(2, Qt::DescendingOrder);
	tree->header()->setStretchLastSection(false);
	tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
	tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);

	return tree;
}

StatisticsWin::StatisticsWin(DataBase *db, DataBase::Id medium, QWidget *parent) : QDialog(parent)
{
	const QLocale locale;
	const Data	  data = collect(db, medium);
	const bool	  whole	 = (medium == FolderRecord::TopLevel);
	const QString name	 = whole ? QFileInfo(db->file()).completeBaseName() : data.perMedium.isEmpty() ? QString() : data.perMedium.constFirst().name;

	setWindowTitle(tr("Statistics: %1").arg(name));
	resize(620, 480);

	QVBoxLayout *layout = new QVBoxLayout(this);
	if(data.ok) {
		QWidget		*overview = new QWidget;
		QFormLayout *form	  = new QFormLayout(overview);
		const auto	 row	  = [&](const QString &label, const QString &text) { form->addRow(label, new QLabel(text)); };
		const auto	 sum	  = [&](const Sum &value) {
			QStringList parts = {tr("%1 files").arg(locale.toString(value.files)), locale.formattedDataSize(value.size)};
			if(value.duration > 0) parts << playingTime(value.duration);
			return parts.join(", ");
		};
		if(whole) row(tr("Media:"), locale.toString(data.media));
		row(tr("Folders:"), locale.toString(data.folders));
		row(tr("All files:"), sum(data.all));
		row(tr("Photos:"), sum(data.photos));
		row(tr("Films:"), sum(data.films));
		row(tr("Music:"), sum(data.music));
		row(tr("Documents:"), sum(data.documents));
		row(tr("Other files:"), sum(data.other));
		row(tr("Unreadable:"), locale.toString(data.unreadable));
		row(tr("Not read yet:"), locale.toString(data.pending));
		if(whole) row(tr("Size of the catalog:"), locale.formattedDataSize(QFileInfo(db->file()).size()));
		row(whole ? tr("Pictures in it:") : tr("Pictures in the catalog:"), QString("%1, %2").arg(locale.toString(data.previews), locale.formattedDataSize(data.previewBytes)));

		QTabWidget *tabs = new QTabWidget;
		tabs->addTab(overview, tr("Overview"));
		if(whole) tabs->addTab(table(tr("Medium"), data.perMedium, data.all), tr("Media"));
		tabs->addTab(table(tr("File type"), data.perType, data.all), tr("File types"));
		tabs->addTab(table(tr("Codec"), data.perCodec, data.all), tr("Codecs"));
		tabs->addTab(table(tr("Resolution"), data.perResolution, data.films), tr("Resolutions"));
		layout->addWidget(tabs);
	} else {
		layout->addWidget(new QLabel(tr("The catalog cannot be read.")));
	}

	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
	connect(buttons, &QDialogButtonBox::rejected, this, &StatisticsWin::reject);
	layout->addWidget(buttons);
}
