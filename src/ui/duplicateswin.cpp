// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "duplicateswin.h"

#include "duplicates.h"
#include "icons.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QVBoxLayout>

DuplicatesWin::DuplicatesWin(const FolderTreePointer &tree, const DuplicateChoice &choice, QWidget *parent) : QDialog(parent), mTree(tree), mChoice(choice)
{
	setWindowTitle(tr("Search for duplicates"));
	resize(620, 640);

	QLabel *note = new QLabel(tr("Every film in the ticked folders is compared with all others there, and so are photos and albums. A tick applies to all folders below."));
	note->setWordWrap(true);

	mFolders = new QTreeWidget;
	mFolders->setObjectName("folders");
	mFolders->setHeaderHidden(true);
	mFolders->setUniformRowHeights(true);
	QTreeWidgetItem *root = new QTreeWidgetItem(mFolders, {tr("All media")});
	root->setData(0, Qt::UserRole, 0);
	root->setIcon(0, Icons::get("database"));
	addChildren(root, 0);
	root->setExpanded(true);
	// a large catalog has more folders than anybody will open
	connect(mFolders, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem *item) {
		if(item->childCount() > 0 && item->child(0)->data(0, Qt::UserRole).isValid()) return;
		qDeleteAll(item->takeChildren());
		addChildren(item, item->data(0, Qt::UserRole).toInt());
		refresh();
	});
	connect(mFolders, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item) {
		const int		   node	  = item->data(0, Qt::UserRole).toInt();
		const DataBase::Id folder = mTree->nodes().at(node).id;
		// Qt ticks what was ticked in part, but with a series folder in it that is all it can be
		const bool partly = (mStates.value(node, Qt::Unchecked) == Qt::PartiallyChecked) && mChoice.takes(*mTree, folder);
		mChoice.choose(*mTree, folder, (item->checkState(0) == Qt::Checked) && !partly);
		refresh();
	});

	mExceptions = new QPlainTextEdit(mChoice.exceptions.join('\n'));
	mExceptions->setObjectName("exceptions");
	mExceptions->setMaximumHeight(mExceptions->fontMetrics().lineSpacing() * 5 + 16);
	mExceptions->setTabChangesFocus(true);
	connect(mExceptions, &QPlainTextEdit::textChanged, this, [this] {
		mChoice.exceptions.clear();
		const QStringList lines = mExceptions->toPlainText().split('\n');
		for(const QString &line : lines) if(!line.trimmed().isEmpty()) mChoice.exceptions << line.trimmed();
		refresh();
	});
	QLabel *names = new QLabel(tr("&Never search folders with these names, one in each line. For series, where the files have the same names everywhere. \"Find duplicate series\" compares the folders in them:"));
	names->setWordWrap(true);
	names->setBuddy(mExceptions);

	mSimilar = new QCheckBox(tr("Also &similar titles, for typing errors"));
	mSimilar->setObjectName("similar");
	mSimilar->setChecked(mChoice.similar);
	mSimilar->setToolTip(tr("Also finds films that only sound alike. They get a question mark."));
	connect(mSimilar, &QCheckBox::toggled, this, [this](bool on) { mChoice.similar = on; });

	mApart = new QCheckBox(tr("Also show what was marked as &no duplicate"));
	mApart->setObjectName("apart");
	mApart->setChecked(mChoice.apart);
	mApart->setToolTip(tr("Then the menu can take that back for the selected files"));
	connect(mApart, &QCheckBox::toggled, this, [this](bool on) { mChoice.apart = on; });

	mCount = new QLabel;
	mCount->setObjectName("count");

	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	QPushButton		 *usual	  = buttons->addButton(tr("Default"), QDialogButtonBox::ResetRole);
	usual->setAutoDefault(false);
	connect(usual, &QPushButton::clicked, this, [this] {
		mChoice.folders.clear();
		mSimilar->setChecked(false);
		mApart->setChecked(false);
		mExceptions->setPlainText(Duplicates::usualExceptions().join('\n'));
		refresh();
	});
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

	QVBoxLayout *layout = new QVBoxLayout(this);
	layout->addWidget(note);
	layout->addWidget(mFolders, 1);
	layout->addWidget(names);
	layout->addWidget(mExceptions);
	layout->addWidget(mSimilar);
	layout->addWidget(mApart);
	layout->addWidget(mCount);
	layout->addWidget(buttons);
	refresh();
}

void DuplicatesWin::setFilms(const Films &films)
{
	mFilms	 = films;
	mCounted = true;
	refresh();
}

void DuplicatesWin::addChildren(QTreeWidgetItem *item, int node)
{
	const QSignalBlocker block(mFolders);
	const QList<int>	 children = mTree->nodes().at(node).children;

	for(int child : children) {
		const FolderTree::Node &folder = mTree->nodes().at(child);
		QTreeWidgetItem		   *entry  = new QTreeWidgetItem(item, {folder.name});
		entry->setData(0, Qt::UserRole, child);
		entry->setIcon(0, Icons::get(Icons::forFolder(folder.type)));
		if(!folder.children.isEmpty()) new QTreeWidgetItem(entry);		// filled when it is opened
	}
}

void DuplicatesWin::refresh()
{
	const QSignalBlocker			block(mFolders);
	const QList<FolderTree::Node> &nodes = mTree->nodes();
	QList<int>						order = {0};
	QList<bool>						taken(nodes.size(), true);
	int								films = 0;

	// from the top: what applies to a folder, unless there is something nearer
	for(qsizetype i = 0; (i < order.size()) && (i < nodes.size()); i++) {
		const int				node  = order.at(i);
		const FolderTree::Node &one	  = nodes.at(node);
		const auto				found = mChoice.folders.constFind(one.id);
		if(found != mChoice.folders.cend())												 taken[node] = *found;
		else if((node > 0) && mChoice.exceptions.contains(one.name, Qt::CaseInsensitive)) taken[node] = false;
		else if(node > 0)																 taken[node] = taken.at(one.parent);
		if(taken.at(node)) films += mFilms.value(one.id);
		order << one.children;
	}
	// from the bottom: whether all below are the same
	QList<Qt::CheckState> &states = mStates;
	states.fill(Qt::Unchecked, nodes.size());
	for(qsizetype i = qMin(order.size(), nodes.size()) - 1; i >= 0; i--) {
		const int node = order.at(i);
		states[node] = taken.at(node) ? Qt::Checked : Qt::Unchecked;
		for(int child : nodes.at(node).children) if(states.at(child) != states.at(node)) states[node] = Qt::PartiallyChecked;
	}

	for(QTreeWidgetItemIterator it(mFolders); *it != nullptr; ++it) {
		const QVariant node = (*it)->data(0, Qt::UserRole);
		if(node.isValid()) (*it)->setCheckState(0, states.at(node.toInt()));
	}
	mFolders->viewport()->update();
	mCount->setText(mCounted ? tr("%n film(s) are compared", nullptr, films) : QString());
}
