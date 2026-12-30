// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "unreadablewin.h"

#include "appsettings.h"

#include <QClipboard>
#include <QDialogButtonBox>
#include <QDir>
#include <QGuiApplication>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QSqlError>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

static const int MostFiles = 5000;		// of a medium

UnreadableWin::UnreadableWin(QWidget *parent) : QDialog(parent)
{
	setWindowTitle(tr("Unreadable files"));

	mText = new QLabel;
	mText->setTextFormat(Qt::PlainText);
	mText->setWordWrap(true);

	mList = new QTreeWidget;
	mList->setObjectName("files");
	mList->setRootIsDecorated(false);
	mList->setUniformRowHeights(true);
	mList->setAlternatingRowColors(true);
	mList->setTextElideMode(Qt::ElideMiddle);
	mList->setHeaderLabels({tr("File"), tr("Reason"), tr("Folder")});
	mList->header()->setStretchLastSection(true);
	mList->setColumnWidth(0, 280);
	mList->setColumnWidth(1, 320);

	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
	mCopy = buttons->addButton(tr("Copy list"), QDialogButtonBox::ActionRole);
	mCopy->setAutoDefault(false);
	connect(mCopy, &QPushButton::clicked, this, &UnreadableWin::copy);
	connect(buttons, &QDialogButtonBox::rejected, this, &UnreadableWin::reject);

	QVBoxLayout *layout = new QVBoxLayout(this);
	layout->addWidget(mText);
	layout->addWidget(mList, 1);
	layout->addWidget(buttons);
	resize(900, 360);
	restoreGeometry(AppSettings().value("unreadableGeometry").toByteArray());
	connect(this, &QDialog::finished, this, [this] {
		AppSettings().setValue("unreadableGeometry", saveGeometry());
		QStringList tokens;
		for(const Medium &medium : std::as_const(mMedia)) if(medium.state == Loaded) tokens << medium.token;
		emit seen(tokens);
	});
}

bool UnreadableWin::load(DataBase &db, DataBase::Id medium, Files &files)
{
	struct Folder {
		DataBase::Id medium = 0;
		QString		 path;
	};
	QHash<DataBase::Id, Folder> folders;
	QSqlQuery query = db.newQuery(), above = db.newQuery();

	files = Files();
	above.prepare("SELECT parent, name FROM Folder WHERE id = ?");
	const auto folderOf = [&](DataBase::Id id, Folder &folder) {
		const auto known = folders.constFind(id);
		if(known != folders.constEnd()) {
			folder = *known;
			return true;
		}
		QStringList	 names;
		DataBase::Id top = id;
		for(int depth = 0; depth < 1000; depth++) {
			above.bindValue(0, top);
			if(!above.exec()) return false;
			if(!above.next()) break;
			const DataBase::Id parent = above.value(0).toLongLong();
			names.prepend(above.value(1).toString());
			above.finish();
			if(parent == 0) break;
			top = parent;
		}
		folder = Folder{top, names.join(" / ")};
		folders.insert(id, folder);
		return true;
	};

	query.setForwardOnly(true);
	// "status <> 0" lets SQLite use the small index of unfinished files
	if(!query.exec("SELECT folder, filename, error FROM Entry WHERE status <> 0 AND status = 3 ORDER BY id")) return false;
	while(query.next()) {
		Folder folder;
		if(!folderOf(query.value(0).toLongLong(), folder)) return false;
		if(folder.medium != medium) continue;
		if(files.files.size() >= MostFiles) {
			files.more = true;
			break;
		}
		files.files << File{folder.path, query.value(1).toString(), query.value(2).toString()};
	}
	return !query.lastError().isValid();
}

void UnreadableWin::clear()
{
	mMedia.clear();
	fill();
}

void UnreadableWin::add(DataBase::Id medium, const QString &name, const QString &token, const QStringList &folders)
{
	mMedia.removeIf([medium](const Medium &known) { return known.id == medium; });
	Medium added;
	added.id	  = medium;
	added.name	  = name;
	added.token	  = token;
	added.folders = folders;
	mMedia << added;
	fill();
}

void UnreadableWin::setFiles(DataBase::Id medium, const Files &files, const QStringList &folders)
{
	for(Medium &known : mMedia) {
		if(known.id != medium) continue;
		known.files	  = files;
		known.folders = folders;
		known.state = Loaded;
	}
	fill();
}

bool UnreadableWin::shows(DataBase::Id medium) const
{
	return std::any_of(mMedia.cbegin(), mMedia.cend(), [medium](const Medium &known) { return known.id == medium; });
}

QString UnreadableWin::token(DataBase::Id medium) const
{
	for(const Medium &known : mMedia) if(known.id == medium) return known.token;
	return QString();
}

void UnreadableWin::setFailed(DataBase::Id medium)
{
	for(Medium &known : mMedia) if(known.id == medium) known.state = Failed;
	fill();
}

void UnreadableWin::fill()
{
	QStringList				 lines;
	QList<QTreeWidgetItem *> items;
	const auto add = [&items](const QString &file, const QString &reason, const QString &folder) {
		QTreeWidgetItem *item = new QTreeWidgetItem({file, QString(reason).replace('\n', ' '), folder});
		for(int column = 0; column < 3; column++) item->setToolTip(column, "<span>" + item->text(column).toHtmlEscaped() + "</span>");
		items << item;
	};

	for(const Medium &medium : std::as_const(mMedia)) {
		for(const QString &folder : medium.folders) add(QString(), tr("No access to this folder"), medium.name + " / " + QDir::toNativeSeparators(folder));
		for(const File &file : medium.files.files) add(file.name, file.reason.isEmpty() ? tr("Unknown") : file.reason, file.folder);

		QString text;
		if(medium.state == Loading)		text = tr("Looking in the catalog ...");
		else if(medium.state == Failed) text = tr("The catalog cannot be read.");
		else if(medium.files.more)		text = tr("Only the first %1 unreadable files are shown.").arg(QLocale().toString(MostFiles));
		else if(medium.files.files.isEmpty()) text = tr("No unreadable files");
		else							text = tr("%n unreadable file(s)", nullptr, static_cast<int>(medium.files.files.size()));
		if(!medium.folders.isEmpty()) text += ", " + tr("%n folder(s) without access", nullptr, static_cast<int>(medium.folders.size()));
		lines << medium.name + ": " + text;
	}
	mText->setText(lines.join('\n'));
	mList->clear();
	mList->addTopLevelItems(items);
	mCopy->setEnabled(!items.isEmpty());
}

void UnreadableWin::copy()
{
	QStringList lines;

	for(int i = 0; i < mList->topLevelItemCount(); i++) {
		const QTreeWidgetItem *item = mList->topLevelItem(i);
		lines << QStringList{item->text(2), item->text(0), item->text(1)}.join('\t');
	}
	QGuiApplication::clipboard()->setText(lines.join('\n'));
}
