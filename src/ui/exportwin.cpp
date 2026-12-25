// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "exportwin.h"

#include "appsettings.h"
#include "icons.h"

#include <QCheckBox>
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
#include <QStandardPaths>
#include <QVBoxLayout>

ExportWin::ExportWin(const QList<Scope> &scopes, bool encrypted, QWidget *parent) : QDialog(parent), mScopes(scopes)
{
	const AppSettings settings;

	setWindowTitle(tr("Export as web pages"));
	mScope = new QComboBox;
	for(const Scope &scope : scopes) mScope->addItem(scope.text);
	mTitle	= new QLineEdit;
	mFolder = new QLineEdit(settings.value("export/folder", QDir::toNativeSeparators(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))).toString());
	QPushButton *choose = new QPushButton(Icons::get("folder-open"), tr("Choose ..."));
	choose->setAutoDefault(false);
	QHBoxLayout *line = new QHBoxLayout;
	line->addWidget(mFolder, 1);
	line->addWidget(choose);
	mView = new QComboBox;
	mView->addItems({tr("Tiles"), tr("List")});
	mView->setCurrentIndex(settings.value("export/list", false).toBool() ? 1 : 0);
	mView->setToolTip(tr("What is shown first, both can be chosen on the pages"));
	mPages = new QCheckBox(tr("One page for each file, with all its details"));
	mPages->setChecked(settings.value("export/pages", true).toBool());
	mPages->setToolTip(tr("With hundreds of thousands of files the export gets much smaller without them"));
	mLarge = new QCheckBox(tr("Large previews and all pictures of films"));
	mLarge->setChecked(settings.value("export/large", true).toBool());
	mPositions = new QCheckBox(tr("Positions of photos (GPS)"));
	mPositions->setChecked(settings.value("export/positions", true).toBool());
	mPositions->setToolTip(tr("With a link to the map that is chosen in the menu \"View\""));

	mNote = new QLabel;
	mNote->setWordWrap(true);
	mNote->setTextFormat(Qt::PlainText);
	QFormLayout *form = new QFormLayout;
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	form->addRow(tr("Export:"), mScope);
	form->addRow(tr("Title:"), mTitle);
	form->addRow(tr("Folder:"), line);
	form->addRow(tr("View:"), mView);
	form->addRow(QString(), mPages);
	form->addRow(QString(), mLarge);
	form->addRow(QString(), mPositions);
	mButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	mButtons->button(QDialogButtonBox::Ok)->setText(tr("Export"));

	QVBoxLayout *layout = new QVBoxLayout(this);
	layout->addLayout(form);
	layout->addWidget(mNote);
	if(encrypted) {
		QLabel *open = new QLabel("<b>" + tr("This catalog is protected by a password, the exported pages are not: everybody can read them.").toHtmlEscaped() + "</b>");
		open->setWordWrap(true);
		layout->addWidget(open);
	}
	layout->addStretch(1);
	layout->addWidget(mButtons);

	connect(mScope, &QComboBox::currentIndexChanged, this, &ExportWin::scopeChanged);
	connect(mTitle, &QLineEdit::textChanged, this, &ExportWin::update);
	connect(mFolder, &QLineEdit::textChanged, this, &ExportWin::update);
	connect(mPages, &QCheckBox::toggled, this, &ExportWin::update);
	connect(choose, &QPushButton::clicked, this, [this] {
		const QString folder = QFileDialog::getExistingDirectory(this, windowTitle(), mFolder->text());
		if(!folder.isEmpty()) mFolder->setText(QDir::toNativeSeparators(folder));
	});
	connect(mButtons, &QDialogButtonBox::accepted, this, &ExportWin::accept);
	connect(mButtons, &QDialogButtonBox::rejected, this, &ExportWin::reject);
	scopeChanged();
	update();
	resize(560, sizeHint().height());
}

void ExportWin::scopeChanged()
{
	const Scope &scope = mScopes.at(mScope->currentIndex());

	if(mTitle->text() == mProposed) mTitle->setText(scope.title);		// not what the user has written
	mProposed = scope.title;
}

void ExportWin::update()
{
	const QDir folder(options().folder);
	mNote->setText(tr("All pages go into this new folder: %1").arg(folder.exists() ? QDir::toNativeSeparators(folder.absoluteFilePath(HtmlExport::folderName(folder, mTitle->text()))) : QString("-")) + '\n' + tr("They need no internet, start with \"index.html\"."));
	mLarge->setEnabled(mPages->isChecked());
	mPositions->setEnabled(mPages->isChecked());
	mButtons->button(QDialogButtonBox::Ok)->setEnabled(!mTitle->text().trimmed().isEmpty() && !mFolder->text().trimmed().isEmpty());
}

HtmlExport::Options ExportWin::options() const
{
	const Scope		   &scope = mScopes.at(mScope->currentIndex());
	HtmlExport::Options options;

	options.folder	  = QDir::fromNativeSeparators(mFolder->text().trimmed());
	options.title	  = mTitle->text().trimmed();
	options.below	  = scope.below;
	options.files	  = scope.files;
	options.pages	  = mPages->isChecked();
	options.large	  = mLarge->isChecked();
	options.positions = mPositions->isChecked();
	options.map		  = MapLink::service();
	options.list	  = (mView->currentIndex() == 1);
	return options;
}

void ExportWin::accept()
{
	if(!QDir(options().folder).exists() || !QDir::isAbsolutePath(options().folder)) {
		QMessageBox::warning(this, windowTitle(), tr("This folder does not exist."));
		return;
	}
	AppSettings settings;
	settings.setValue("export/folder", mFolder->text().trimmed());
	settings.setValue("export/list", mView->currentIndex() == 1);
	settings.setValue("export/pages", mPages->isChecked());
	settings.setValue("export/large", mLarge->isChecked());
	settings.setValue("export/positions", mPositions->isChecked());
	QDialog::accept();
}
