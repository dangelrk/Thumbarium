// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "mediumwin.h"

#include "catalogsettings.h"
#include "scanwin.h"
#include "typeselector.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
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

	mTypes = new TypeSelector;
	mTypes->setInherited(mDB->getSettings()->selection(), CatalogSettings::ownSelection(mDB, medium));
	QLabel *note = new QLabel(tr("Another choice applies as soon as the medium is refreshed."));
	note->setWordWrap(true);

	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	QPushButton		 *ok	  = buttons->button(QDialogButtonBox::Ok);
	ok->setEnabled(loaded);
	connect(mName, &QLineEdit::textChanged, this, [ok, loaded](const QString &text) { ok->setEnabled(loaded && !text.trimmed().isEmpty()); });
	connect(buttons, &QDialogButtonBox::accepted, this, &MediumWin::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &MediumWin::reject);

	QFormLayout *layout = new QFormLayout(this);
	layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	layout->addRow(tr("Name in the catalog:"), mName);
	layout->addRow(tr("Type:"), mType);
	layout->addRow(tr("File types:"), mTypes);
	layout->addRow(note);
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
	const std::optional<TypeSelection> before = CatalogSettings::ownSelection(mDB, mFolder.getId()), own = mTypes->ownSelection();
	if(own && own->isEmpty()) {
		QMessageBox::warning(this, windowTitle(), tr("Please choose at least one file type."));
		return;
	}
	const TypeSelection &all	 = mDB->getSettings()->selection();
	const bool			 other	 = (before.value_or(all) != own.value_or(all));
	const bool			 written = mDB->beginTransaction() && mFolder.save() && ((own == before) || CatalogSettings::setOwnSelection(mDB, mFolder.getId(), own))
								   && (!other || CatalogSettings::selectionChanged(mDB, mFolder.getId())) && mDB->commit();
	if(!written) {
		mDB->rollback();
		QMessageBox::critical(this, windowTitle(), tr("The catalog cannot be written."));
		return;
	}
	QDialog::accept();
}
