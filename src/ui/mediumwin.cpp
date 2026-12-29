// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "mediumwin.h"

#include "background.h"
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
#include <QSemaphore>
#include <QThread>

#include <atomic>
#include <memory>

namespace {

struct Change {
	DataBase::Id	   medium = 0;
	QString			   token;
	QString			   name;
	FolderRecord::Type type = FolderRecord::FR_UNKNOWN;
	std::optional<TypeSelection> own;
	bool			   ownChanged = false;
	bool			   otherFiles = false;		// than before
};
enum Outcome {
	Written,
	Taken,
	Failed
};
// Cancelling counts until it is being written, not in between
enum Phase {
	Trying,
	Writing,
	Stopped
};

} // namespace

// Not in the thread of the window: a scan may be writing just now, and that takes a while
static Outcome write(const QString &catalog, const Change &change, std::atomic<int> &phase)
{
	DataBase db;

	db.setFile(catalog);
	db.setPatience(1000);
	if(!db.init()) return Failed;
	while(phase != Stopped) {
		if((!db.isOpen() && !db.open()) || !db.beginTransaction()) {
			if(!db.isBusy()) return Failed;
			QThread::msleep(50);
			continue;
		}

		QSqlQuery query = db.newQuery();
		query.prepare("SELECT ifnull(token, '') FROM Folder WHERE id = ? AND parent IS NULL");
		query.addBindValue(change.medium);
		bool ok = query.exec() && query.next() && (query.value(0).toString() == change.token);
		query.finish();
		query.prepare("SELECT 1 FROM Folder WHERE parent IS NULL AND name = ? AND id <> ?");
		query.addBindValue(change.name);
		query.addBindValue(change.medium);
		ok = ok && query.exec();
		if(ok && query.next()) return Taken;
		query.finish();
		query.prepare("UPDATE Folder SET name = ?, type = ? WHERE id = ?");
		query.addBindValue(change.name);
		query.addBindValue(static_cast<int>(change.type));
		query.addBindValue(change.medium);
		ok = ok && query.exec() && (!change.ownChanged || CatalogSettings::setOwnSelection(&db, change.medium, change.own)) && (!change.otherFiles || CatalogSettings::selectionChanged(&db, change.medium));
		query.clear();
		int trying = Trying;
		if(ok && !phase.compare_exchange_strong(trying, Writing)) {
			db.rollback();
			break;
		}
		if(ok && db.commit()) return Written;
		const bool busy = ok && db.isBusy();		// somebody is reading
		db.rollback();
		phase = Trying;
		if(!busy) return Failed;
	}
	return Failed;
}

MediumWin::MediumWin(DataBase *db, DataBase::Id medium, QWidget *parent, const QStringList &taken, bool reading) : QDialog(parent), mDB(db), mFolder(db), mTaken(taken)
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
	mTypes->setEnabled(!reading);
	QLabel *note = new QLabel(reading ? tr("The medium is being read just now, its file types can be changed when that is done.") : tr("Another choice applies as soon as the medium is refreshed."));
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
	const auto taken = [&] { QMessageBox::warning(this, windowTitle(), tr("A medium with the name %1 already exists. Please choose another name.").arg(plain(name))); };
	if((name != mFolder.getName()) && (mTaken.contains(name) || mDB->folderExists(name, FolderRecord::TopLevel))) {
		taken();
		return;
	}

	const std::optional<TypeSelection> before = CatalogSettings::ownSelection(mDB, mFolder.getId()), own = mTypes->ownSelection();
	if(own && own->isEmpty()) {
		QMessageBox::warning(this, windowTitle(), tr("Please choose at least one file type."));
		return;
	}
	const TypeSelection &all = mDB->getSettings()->selection();
	Change change;
	change.medium	  = mFolder.getId();
	change.token	  = mToken;
	change.name		  = name;
	change.type		  = (mType->currentIndex() >= 0) ? static_cast<FolderRecord::Type>(mType->currentData().toInt()) : mFolder.getType();
	change.own		  = own;
	change.ownChanged = mTypes->isEnabled() && (own != before);
	change.otherFiles = mTypes->isEnabled() && (before.value_or(all) != own.value_or(all));

	struct State {
		std::atomic<int> phase{Trying};
		QSemaphore		 finished;
		Outcome			 outcome = Failed;
	};
	const auto	  state = std::make_shared<State>();
	const QString text	= tr("Writing to the catalog ...");
	bool		  ended = Background::run(this, text, [state, change, file = mDB->file()] {
		 state->outcome = write(file, change, state->phase);
		 state->finished.release();
	 });
	while(!ended) {
		int trying = Trying;
		if(state->phase.compare_exchange_strong(trying, Stopped)) return;		// nothing is changed, the user can try again
		ended = Background::run(this, text, [state] {
			state->finished.acquire();
			state->finished.release();
		});
	}
	if(state->outcome == Taken) {
		taken();
		return;
	}
	if(state->outcome == Failed) {
		QMessageBox::critical(this, windowTitle(), tr("The catalog cannot be written."));
		return;
	}
	DriveBox::remember(mToken, drive());
	QDialog::accept();
}
