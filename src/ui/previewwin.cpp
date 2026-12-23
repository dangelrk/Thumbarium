// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "previewwin.h"

#include "appsettings.h"
#include "icons.h"

#include <QHBoxLayout>
#include <QShortcut>
#include <QToolButton>

PreviewWin::PreviewWin(DataBase *db, const EntryModel *model, int row, const PreviewView::ChooseFunction &choose, QWidget *parent) : QDialog(parent), mDB(db), mModel(model), mRow(row)
{
	setWindowFlag(Qt::WindowMaximizeButtonHint);
	resize(900, 700);
	restoreGeometry(AppSettings().value("previewGeometry").toByteArray());

	mView = new PreviewView;
	mView->setChooser(choose);
	mView->showZoomBar();
	const auto button = [this](const QString &icon, const QString &text, int step) {
		QToolButton *result = new QToolButton;
		result->setIcon(Icons::get(icon));
		result->setIconSize(QSize(32, 32));
		result->setToolTip(text);
		result->setAutoRaise(true);
		result->setFocusPolicy(Qt::NoFocus);
		result->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
		connect(result, &QToolButton::clicked, this, [this, step] { go(mRow + step); });
		return result;
	};

	QHBoxLayout *layout = new QHBoxLayout(this);
	layout->addWidget(button("chevron-left", tr("Previous (Page Up)"), -1));
	layout->addWidget(mView, 1);
	layout->addWidget(button("chevron-right", tr("Next (Page Down)"), 1));

	const auto shortcut = [this](const QKeySequence &key, int step) { connect(new QShortcut(key, this), &QShortcut::activated, this, [this, step] { go(mRow + step); }); };
	shortcut(Qt::Key_PageUp, -1);
	shortcut(Qt::Key_PageDown, 1);
	connect(mView, &PreviewView::doubleClicked, this, &PreviewWin::accept);
	connect(this, &QDialog::finished, this, [this] { AppSettings().setValue("previewGeometry", saveGeometry()); });

	connect(model, &QAbstractItemModel::modelReset, this, &PreviewWin::modelChanged);

	go(row);
}

// A job may have finished meanwhile: stay with the file, whatever its row is now
void PreviewWin::modelChanged()
{
	const int row = mModel->rowOf(mEntry);

	if(row >= 0)					 go(row);
	else if(mModel->rowCount() == 0) reject();
	else							 go(qMin(mRow, mModel->rowCount() - 1));
}

void PreviewWin::go(int row)
{
	if((row < 0) || (row >= mModel->rowCount())) return;

	mRow   = row;
	mEntry = mModel->item(row).id;
	setWindowTitle(tr("%1 (%2 of %3)").arg(mModel->item(row).name).arg(row + 1).arg(mModel->rowCount()));
	mView->showEntry(mDB, mModel->item(row).id);
}
