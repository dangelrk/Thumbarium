// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "detailpanel.h"

#include "tags.h"

#include "database.h"
#include "entrydelegate.h"
#include "entrydetail.h"
#include "icons.h"

#include <QDateTime>
#include <QLabel>
#include <QLocale>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

// Lets a long name break where people would break it
static QString breakable(const QString &text)
{
	QString result;
	int		run = 0;

	for(const QChar c : text) {
		result += c;
		run = c.isSpace() ? 0 : run + 1;
		if((c == '_') || (c == '-') || (c == '.') || (c == '/') || (run >= 25)) {
			result += QChar(0x200b);
			run = 0;
		}
	}

	return result;
}

// "A4 (210 x 297 mm)"
static QString pageFormat(int width, int height)
{
	struct Format {
		const char *name;
		int			width;
		int			height;
	};
	static const Format formats[] = {{"A0", 841, 1189}, {"A1", 594, 841}, {"A2", 420, 594}, {"A3", 297, 420}, {"A4", 210, 297}, {"A5", 148, 210}, {"A6", 105, 148},
									 {"B4", 250, 353}, {"B5", 176, 250}, {"Letter", 216, 279}, {"Legal", 216, 356}, {"Tabloid", 279, 432}};
	const QString		size	  = QString("%1 x %2 mm").arg(width).arg(height);

	if((width <= 0) || (height <= 0)) return QString();
	for(const Format &format : formats) {
		if((qAbs(qMin(width, height) - format.width) > 2) || (qAbs(qMax(width, height) - format.height) > 2)) continue;
		return QString("%1 (%2)").arg((width > height) ? DetailPanel::tr("%1 landscape").arg(format.name) : QString(format.name), size);
	}

	return size;
}

DetailPanel::DetailPanel(QWidget *parent) : QWidget(parent)
{
	mView = new PreviewView;
	mView->setCompact(true);
	mName = new QLabel;
	mData = new QLabel;
	mOpen = new QPushButton(Icons::get("external-link"), tr("Open original"));	// with the icon at once, or the window grows later

	mEdit = new QPushButton(Icons::get("pencil"), tr("Edit details ..."));
	mEdit->setObjectName("editDetails");

	QFont bold = mName->font();
	bold.setBold(true);
	mName->setFont(bold);
	mName->setWordWrap(true);
	mName->setTextFormat(Qt::PlainText);
	mName->setTextInteractionFlags(Qt::TextSelectableByMouse);
	mData->setWordWrap(true);
	for(QLabel *label : {mName, mData}) {
		label->setMinimumWidth(1);
		QSizePolicy policy(QSizePolicy::Ignored, QSizePolicy::Preferred);
		policy.setHeightForWidth(true);
		label->setSizePolicy(policy);
	}
	mData->setTextFormat(Qt::RichText);
	mData->setTextInteractionFlags(Qt::TextSelectableByMouse);

	mClear = new QTimer(this);
	mClear->setSingleShot(true);
	mClear->setInterval(200);
	connect(mClear, &QTimer::timeout, mView, &PreviewView::clear);

	QVBoxLayout *layout = new QVBoxLayout(this);
	layout->addWidget(mView, 1);
	layout->addWidget(mName);
	layout->addWidget(mData);
	layout->addWidget(mEdit);
	layout->addWidget(mOpen);

	connect(mView, &PreviewView::doubleClicked, this, &DetailPanel::previewRequested);
	connect(mOpen, &QPushButton::clicked, this, &DetailPanel::openRequested);
	connect(mEdit, &QPushButton::clicked, this, &DetailPanel::editRequested);
	clear();
}

void DetailPanel::clear()
{
	mEntry = 0;
	mClear->stop();
	mView->clear();
	mName->clear();
	mOpen->setEnabled(false);
	mEdit->setEnabled(false);
	mRows.clear();
	mData->clear();
}

void DetailPanel::addRow(const QString &label, const QString &text)
{
	if(!text.isEmpty()) mRows += QString("<tr><td style=\"padding-right: 10px\">%1</td><td>%2</td></tr>").arg(label.toHtmlEscaped(), breakable(text).toHtmlEscaped().replace('\n', "<br>"));
}

void DetailPanel::showEntry(CatalogReader *reader, const EntryModel::Item &item, const FolderTree &tree)
{
	const bool same = (item.id == mEntry) && !item.isFolder;

	if(!same) mFailures = 0;
	mEntry = item.isFolder ? 0 : item.id;
	mName->setText(breakable(item.name));
	mOpen->setIcon(Icons::get("external-link"));
	mEdit->setIcon(Icons::get("pencil"));
	mEdit->setEnabled(!item.isFolder);
	mOpen->setEnabled(!item.isFolder && (item.type != FileType::GT_UNKNOWN));
	mRows.clear();
	addRow(tr("Place:"), tree.path(item.folder));
	mPlace = mRows;
	if(item.isFolder || (reader == nullptr)) {
		mClear->stop();
		mView->clear();
		mData->setText("<table>" + mPlace + "</table>");
		return;
	}

	addRow(tr("Size:"), QLocale().formattedDataSize(item.size));
	mPlace = mRows;
	if(!same) {
		mData->setText("<table>" + mPlace + "</table>");
		mClear->start();
	}
	const QPointer<DetailPanel> self(this);
	reader->replace([self, item](const CatalogReader::Reading &reading) {
		Data	  data;
		QSqlQuery query = reading.db.newQuery();
		query.prepare("SELECT mtime, error FROM Entry WHERE id = ?");
		query.addBindValue(item.id);
		if(!query.exec()) return false;
		if(query.next()) {
			data.modified = query.value(0).toLongLong();
			data.error	  = query.value(1).toString();
		}
		query.finish();
		data.known = data.detail.load(&reading.db, item.id);
		if(!EntryMeta::load(&reading.db, item.id, data.own)) return false;
		if(!data.pictures.load(&reading.db, item.source())) return false;
		reading.deliver([self, item, data] { if((self != nullptr) && (self->mEntry == item.id)) self->showData(item, data); });
		return true;
	}, [self] {
		// a damaged place in the catalog is no reason to try forever
		if((self != nullptr) && (++self->mFailures <= 3)) emit self->failed();
	});
}

void DetailPanel::showData(const EntryModel::Item &item, const Data &data)
{
	const QLocale	   locale;
	const EntryDetail &detail = data.detail;

	mClear->stop();
	mView->showPictures(item.id, data.pictures);
	mRows = mPlace;

	if(data.known) {
		if(detail.width > 0) addRow(tr("Resolution:"), QString("%1 x %2").arg(detail.width).arg(detail.height));
		if(detail.durationMs > 0) addRow(tr("Length:"), EntryDelegate::formatDuration(detail.durationMs));
		addRow(tr("Format:"), (detail.frameRate > 0.0) ? tr("%1, %2 pictures/s").arg(Tags::codecName(detail.codec), locale.toString(detail.frameRate, 'g', 4)) : Tags::codecName(detail.codec));
		if(detail.bitRate > 0) addRow(tr("Bit rate:"), tr("%1 kbit/s").arg(locale.toString(detail.bitRate)));
		if(detail.pages > 0) addRow(tr("Pages:"), locale.toString(detail.pages));
		addRow(tr("Page size:"), pageFormat(detail.pageWidth, detail.pageHeight));
		addRow(tr("Audio:"), detail.audio);
		addRow(tr("Subtitles:"), detail.subtitles);
		const QDateTime taken = QDateTime::fromString(detail.taken, Qt::ISODate);
		if(taken.isValid()) addRow(tr("Taken:"), locale.toString(taken, QLocale::ShortFormat));
		const EntryMeta::Values read = detail.values(item.type == FileType::GT_AUDIO);
		for(const EntryMeta::Value &value : read) {
			// people know better
			const QString own = EntryDetail::replacing(value.name);
			if(std::none_of(data.own.cbegin(), data.own.cend(), [&own](const EntryMeta::Value &other) { return other.name == own; })) addRow(EntryDetail::fieldTitle(value.name) + ':', EntryDetail::text(value.name, value.value));
		}
		if(detail.damaged) addRow(tr("Encrypted details:"), tr("damaged"));
		if(detail.latitude && detail.longitude) addRow(tr("Position:"), QString("%1, %2").arg(*detail.latitude, 0, 'f', 5).arg(*detail.longitude, 0, 'f', 5));
		addRow((item.type == FileType::GT_AUDIO) ? tr("More:") : tr("Content:"), detail.info);
	}

	for(qsizetype i = 0; i < data.own.size(); i++) {
		// a name that is there several times is written once
		const bool again = (i > 0) && (data.own.at(i).name == data.own.at(i - 1).name);
		addRow(again ? QString() : EntryDetail::shownName(data.own.at(i).name) + ':', data.own.at(i).value);
	}

	if(data.modified > 0) addRow(tr("Changed:"), locale.toString(QDateTime::fromSecsSinceEpoch(data.modified), QLocale::ShortFormat));
	if(item.status == EntryRecord::ES_FAILED)		addRow(tr("Unreadable:"), data.error);
	else if(item.status == EntryRecord::ES_PARTIAL) addRow(tr("Preview:"), tr("small so far, the large one comes later"));
	else if(item.isWaiting())						addRow(tr("Preview:"), tr("not read yet"));

	mData->setText("<table>" + mRows + "</table>");
}
