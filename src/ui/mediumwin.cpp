// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "mediumwin.h"

#include "catalogsettings.h"
#include "drivebox.h"
#include "plaintext.h"
#include "scanwin.h"
#include "typeselector.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>

MediumWin::MediumWin(DataBase *db, DataBase::Id medium, QWidget *parent, const QStringList &taken) : QDialog(parent), mDB(db), mFolder(db), mTaken(taken)
{
	setWindowTitle(tr("Edit medium"));
	setMinimumWidth(420);

	const bool loaded = mFolder.load(medium);
	mToken = token();
	mName = new QLineEdit(loaded ? mFolder.getName() : QString());
	mName->selectAll();
	mType = ScanWin::createTypeBox();
	mType->setCurrentIndex(loaded ? mType->findData(mFolder.getType()) : -1);		// -1: a type not to choose here, it stays

	mDrive = DriveBox::create();
	DriveBox::setKind(mDrive, DriveBox::remembered(mToken));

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
	layout->addRow(tr("Read from:"), mDrive);
	layout->addRow(tr("File types:"), mTypes);
	layout->addRow(note);
	layout->addRow(buttons);
}

QString MediumWin::name() const
{
	return mName->text().trimmed();
}

Drive::Kind MediumWin::drive() const
{
	return DriveBox::kind(mDrive);
}

QString MediumWin::token() const
{
	QSqlQuery query = mDB->newQuery();

	query.prepare("SELECT token FROM Folder WHERE id = ?");
	query.addBindValue(mFolder.getId());
	return (query.exec() && query.next()) ? query.value(0).toString() : QString();
}

void MediumWin::accept()
{
	const QString name = this->name();

	if(name.isEmpty()) return;
	if((name != mFolder.getName()) && (mTaken.contains(name) || mDB->folderExists(name, FolderRecord::TopLevel))) {
		QMessageBox::warning(this, windowTitle(), tr("A medium with the name %1 already exists. Please choose another name.").arg(plain(name)));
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
	const bool			 written = mDB->beginTransaction() && (token() == mToken) && mFolder.save() && ((own == before) || CatalogSettings::setOwnSelection(mDB, mFolder.getId(), own))
								   && (!other || CatalogSettings::selectionChanged(mDB, mFolder.getId())) && mDB->commit();
	if(!written) {
		mDB->rollback();
		QMessageBox::critical(this, windowTitle(), tr("The catalog cannot be written."));
		return;
	}
	DriveBox::remember(mToken, drive());
	QDialog::accept();
}
