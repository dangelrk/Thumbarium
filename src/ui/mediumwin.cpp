// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "mediumwin.h"

#include "scanwin.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>

MediumWin::MediumWin(DataBase *db, DataBase::Id medium, QWidget *parent) : QDialog(parent), mDB(db), mFolder(db)
{
	setWindowTitle(tr("Edit medium"));
	setMinimumWidth(420);

	const bool loaded = mFolder.load(medium);
	mName = new QLineEdit(loaded ? mFolder.getName() : QString());
	mName->selectAll();
	mType = ScanWin::createTypeBox();
	mType->setCurrentIndex(loaded ? mType->findData(mFolder.getType()) : -1);		// -1: a type not to choose here, it stays

	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	QPushButton		 *ok	  = buttons->button(QDialogButtonBox::Ok);
	ok->setEnabled(loaded);
	connect(mName, &QLineEdit::textChanged, this, [ok, loaded](const QString &text) { ok->setEnabled(loaded && !text.trimmed().isEmpty()); });
	connect(buttons, &QDialogButtonBox::accepted, this, &MediumWin::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &MediumWin::reject);

	QFormLayout *layout = new QFormLayout(this);
	layout->addRow(tr("Name in the catalog:"), mName);
	layout->addRow(tr("Type:"), mType);
	layout->addRow(buttons);
}

void MediumWin::accept()
{
	const QString name = mName->text().trimmed();

	if(name.isEmpty()) return;
	if((name != mFolder.getName()) && mDB->folderExists(name, FolderRecord::TopLevel)) {
		QMessageBox::warning(this, windowTitle(), tr("A medium with the name %1 already exists. Please choose another name.").arg(name.toHtmlEscaped()));
		return;
	}

	mFolder.setName(name);
	if(mType->currentIndex() >= 0) mFolder.setType(static_cast<FolderRecord::Type>(mType->currentData().toInt()));
	if(!mFolder.save()) {
		QMessageBox::critical(this, windowTitle(), tr("The catalog cannot be written."));
		return;
	}
	QDialog::accept();
}
