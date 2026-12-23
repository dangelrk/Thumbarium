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
#include <QPushButton>
#include <QVBoxLayout>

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

DetailPanel::DetailPanel(QWidget *parent) : QWidget(parent)
{
	mView = new PreviewView;
	mView->setCompact(true);
	mName = new QLabel;
	mData = new QLabel;
	mOpen = new QPushButton(Icons::get("external-link"), tr("Open original"));	// with the icon at once, or the window grows later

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

	QVBoxLayout *layout = new QVBoxLayout(this);
	layout->addWidget(mView, 1);
	layout->addWidget(mName);
	layout->addWidget(mData);
	layout->addWidget(mOpen);

	connect(mView, &PreviewView::doubleClicked, this, &DetailPanel::previewRequested);
	connect(mOpen, &QPushButton::clicked, this, &DetailPanel::openRequested);
	clear();
}

void DetailPanel::clear()
{
	mView->clear();
	mName->clear();
	mOpen->setEnabled(false);
	mRows.clear();
	mData->clear();
}

void DetailPanel::addRow(const QString &label, const QString &text)
{
	if(!text.isEmpty()) mRows += QString("<tr><td style=\"padding-right: 10px\">%1</td><td>%2</td></tr>").arg(label.toHtmlEscaped(), breakable(text).toHtmlEscaped());
}

void DetailPanel::showEntry(DataBase *db, const EntryModel::Item &item)
{
	const QLocale locale;
	EntryRecord	  record(db);
	EntryDetail	  detail;

	clear();
	mView->showEntry(db, item.id);
	mName->setText(breakable(item.name));
	mOpen->setIcon(Icons::get("external-link"));
	mOpen->setEnabled(item.type != FileType::GT_UNKNOWN);

	// medium and folders
	QString		 place;
	DataBase::Id id = item.folder;
	for(FolderRecord folder(db); (id != FolderRecord::TopLevel) && folder.load(id); id = folder.getParent()) {
		place = place.isEmpty() ? folder.getName() : folder.getName() + " / " + place;
	}
	addRow(tr("Place:"), place);
	addRow(tr("Size:"), locale.formattedDataSize(item.size));

	if(detail.load(db, item.id)) {
		if(detail.width > 0) addRow(tr("Resolution:"), QString("%1 x %2").arg(detail.width).arg(detail.height));
		if(detail.durationMs > 0) addRow(tr("Length:"), EntryDelegate::formatDuration(detail.durationMs));
		addRow(tr("Format:"), (detail.frameRate > 0.0) ? tr("%1, %2 pictures/s").arg(Tags::codecName(detail.codec), locale.toString(detail.frameRate, 'g', 4)) : Tags::codecName(detail.codec));
		addRow(tr("Audio:"), detail.audio);
		addRow(tr("Subtitles:"), detail.subtitles);
		const QDateTime taken = QDateTime::fromString(detail.taken, Qt::ISODate);
		if(taken.isValid()) addRow(tr("Taken:"), locale.toString(taken, QLocale::ShortFormat));
		addRow(tr("Camera:"), detail.camera);
		if(detail.latitude && detail.longitude) addRow(tr("Position:"), QString("%1, %2").arg(*detail.latitude, 0, 'f', 5).arg(*detail.longitude, 0, 'f', 5));
	}

	if(record.load(item.id)) {
		if(record.getModified() > 0) addRow(tr("Changed:"), locale.toString(QDateTime::fromSecsSinceEpoch(record.getModified()), QLocale::ShortFormat));
		if(record.getStatus() == EntryRecord::ES_FAILED) addRow(tr("Unreadable:"), record.getError());
		if((record.getStatus() != EntryRecord::ES_OK) && (record.getStatus() != EntryRecord::ES_FAILED)) addRow(tr("Preview:"), tr("not read yet, use \"Refresh\""));
	}

	mData->setText("<table>" + mRows + "</table>");
}
