// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "scanwin.h"

#include "plaintext.h"
#include "background.h"
#include "appsettings.h"
#include "icons.h"
#include "mediumrecord.h"
#include "typeselector.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>

#include <memory>

ScanWin::ScanWin(DataBase *db, QWidget *parent, const QStringList &taken) : QDialog(parent), mDB(db), mTaken(taken)
{
	setWindowTitle(tr("Add medium"));
	setMinimumWidth(520);

	mPath = new QLineEdit;
	mName = new QLineEdit;
	mType = createTypeBox();
	mPhotos = new QComboBox;
	mPhotos->addItem(tr("Automatic"), ScanJob::Automatic);
	mPhotos->addItem(tr("Small pictures first, large ones later"), ScanJob::SmallFirst);
	mPhotos->addItem(tr("Completely at once"), ScanJob::Whole);
	mPhotos->setToolTip(tr("On a slow drive with many photos it takes long to read them completely. The small pictures that cameras store in them are there much sooner."));

	QPushButton *choose = new QPushButton(Icons::get("folder-open"), tr("Choose ..."));
	QHBoxLayout *line	= new QHBoxLayout;
	line->addWidget(mPath);
	line->addWidget(choose);

	mTypes = new TypeSelector;
	mTypes->setInherited(mDB->getSettings()->selection(), std::nullopt);
	mNothing = new QLabel(tr("No file types are chosen, so nothing would be read. Please choose them for this medium, or in the settings of the catalog for all."));
	mNothing->setObjectName("nothing");
	mNothing->setWordWrap(true);

	QLabel *note = new QLabel(tr("The files are only read, never changed. If the medium is already in the catalog, use \"Refresh\" instead."));
	if(mDB->getSettings()->marks() != CatalogSettings::NoMarks) note->setText(note->text() + ' ' + ((mDB->getSettings()->marks() == CatalogSettings::AllMarks) ? tr("A small hidden file is added to recognize the medium.") : tr("On a network drive a small hidden file is added to recognize it.")));
	note->setWordWrap(true);

	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
	mStart = buttons->addButton(tr("Read"), QDialogButtonBox::AcceptRole);

	QFormLayout *layout = new QFormLayout(this);
	layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	layout->addRow(tr("Drive or folder:"), line);
	layout->addRow(tr("Name in the catalog:"), mName);
	layout->addRow(tr("Type:"), mType);
	layout->addRow(tr("Previews of photos:"), mPhotos);
	layout->addRow(tr("File types:"), mTypes);
	layout->addRow(mNothing);
	layout->addRow(note);
	layout->addRow(buttons);

	connect(choose, &QPushButton::clicked, this, &ScanWin::choosePath);
	connect(mPath, &QLineEdit::textChanged, this, &ScanWin::pathChanged);
	connect(mName, &QLineEdit::textChanged, this, &ScanWin::pathChanged);
	connect(mTypes, &TypeSelector::changed, this, &ScanWin::pathChanged);
	connect(mPath, &QLineEdit::editingFinished, this, [this] { pathChanged(); });
	connect(buttons, &QDialogButtonBox::accepted, this, &ScanWin::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &ScanWin::reject);
	pathChanged();
}

QComboBox *ScanWin::createTypeBox()
{
	QComboBox *box = new QComboBox;

	const auto add = [box](FolderRecord::Type type, const QString &text) { box->addItem(Icons::get(Icons::forFolder(type)), text, type); };
	add(FolderRecord::FR_HDD, tr("Hard disk"));
	add(FolderRecord::FR_FLASH, tr("USB stick, memory card"));
	add(FolderRecord::FR_CD, tr("CD"));
	add(FolderRecord::FR_DVD, tr("DVD"));
	add(FolderRecord::FR_BD, tr("Blu-ray"));
	add(FolderRecord::FR_NETWORK, tr("Network drive"));
	add(FolderRecord::FR_FOLDER, tr("Folder"));
	add(FolderRecord::FR_OTHER, tr("Other"));

	return box;
}

bool ScanWin::isTaken(const QString &name) const
{
	return mTaken.contains(name) || mDB->folderExists(name, FolderRecord::TopLevel);
}

QString ScanWin::path() const
{
	return QDir::fromNativeSeparators(mPath->text().trimmed());
}

QString ScanWin::name() const
{
	return mName->text().trimmed();
}

FolderRecord::Type ScanWin::type() const
{
	return static_cast<FolderRecord::Type>(mType->currentData().toInt());
}

ScanJob::Photos ScanWin::photos() const
{
	return static_cast<ScanJob::Photos>(mPhotos->currentData().toInt());
}

std::optional<TypeSelection> ScanWin::ownSelection() const
{
	return mTypes->ownSelection();
}

void ScanWin::choosePath()
{
	const QString chosen = QFileDialog::getExistingDirectory(this, tr("Drive or folder"), path());
	if(chosen.isEmpty()) return;

	mPath->setText(QDir::toNativeSeparators(chosen));

	// propose name and type
	const auto known = std::make_shared<MediumRecord>();
	if(!Background::run(this, tr("Looking at the drive ..."), [known, chosen] { *known = MediumRecord::fromPath(chosen); })) return;
	const MediumRecord medium = *known;
	const bool		   whole  = (medium.subPath == ".") || medium.subPath.isEmpty();
	const QString	   name	  = whole ? medium.label : QDir(chosen).dirName();
	if(!name.isEmpty() && (mName->text().isEmpty() || (mName->text() == mProposedName))) {
		mProposedName = name;
		for(int i = 2; isTaken(mProposedName); i++) mProposedName = QString("%1 (%2)").arg(name).arg(i);
		mName->setText(mProposedName);
	}
	if(medium.isOptical()) {
		// a CD holds up to 900 MB, a DVD up to 17 GB
		const FolderRecord::Type type = (medium.size < 1000000000LL) ? FolderRecord::FR_CD : (medium.size < 18000000000LL) ? FolderRecord::FR_DVD : FolderRecord::FR_BD;
		mType->setCurrentIndex(mType->findData(type));
	} else if(!whole) {
		mType->setCurrentIndex(mType->findData(FolderRecord::FR_FOLDER));
	} else if((type() == FolderRecord::FR_FOLDER) || (type() == FolderRecord::FR_CD) || (type() == FolderRecord::FR_DVD) || (type() == FolderRecord::FR_BD)) {
		mType->setCurrentIndex(mType->findData(FolderRecord::FR_HDD));		// left over from the choice before
	}
}

void ScanWin::pathChanged()
{
	const bool nothing = mTypes->selection().isEmpty();

	mNothing->setVisible(nothing);
	mStart->setEnabled(!path().isEmpty() && !name().isEmpty() && !nothing);
}

void ScanWin::accept()
{
	const auto there = std::make_shared<bool>(false);
	if(!Background::run(this, tr("Looking at the drive ..."), [there, folder = path()] { *there = QDir(folder).exists(); })) return;
	if(!*there) {
		QMessageBox::warning(this, windowTitle(), tr("This folder does not exist."));
		return;
	}
	if(isTaken(name())) {
		QMessageBox::warning(this, windowTitle(), tr("A medium with the name %1 already exists. Please choose another name or use \"Refresh\".").arg(plain(name())));
		return;
	}
	QDialog::accept();
}
