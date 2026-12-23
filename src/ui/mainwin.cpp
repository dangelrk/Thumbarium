// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "mainwin.h"
#include "ui_mainwin.h"

#include <QDebug>
#include <QPushButton>
#include <QFileDialog>
#include <QFile>
#include <QList>
#include "appsettings.h"
#include <QMessageBox>

#include "settingswin.h"
#include "scanwin.h"
#include "cdcatimporter.h"
#include "standbywin.h"

MainWin::MainWin(QWidget *parent) :
	QMainWindow(parent),
	ui(new Ui::MainWin)
{
	ui->setupUi(this);

	disableButtons();

	mDB = nullptr;

	mBrowserView = new BrowserView(ui->centralWidget, ui->centralLayout);
	ui->centralLayout->setStretch(0, 0);
	ui->centralLayout->setStretch(1, 1);
}

MainWin::~MainWin()
{
	AppSettings settings;

	settings.setValue("state", (int)windowState());

	delete ui;
	if(mBrowserView != nullptr) delete mBrowserView;
	if(mDB != nullptr) delete mDB;
}

void MainWin::on_btnOptions_clicked()
{
	SettingsWin *swin = new SettingsWin(0, (mDB != nullptr) ? mDB->getSettings() : nullptr);

	swin->exec();

	delete swin;
}

void MainWin::enableButtons()
{
	ui->btnAddMedia->setEnabled(true);
	ui->btnUpdateMedia->setEnabled(true);
	ui->btnRemoveMedia->setEnabled(true);
	ui->btnSearch->setEnabled(true);
	ui->btnImport->setEnabled(true);
}

void MainWin::disableButtons()
{
	ui->btnAddMedia->setEnabled(false);
	ui->btnUpdateMedia->setEnabled(false);
	ui->btnRemoveMedia->setEnabled(false);
	ui->btnSearch->setEnabled(false);
	ui->btnImport->setEnabled(false);
}

// Opens or creates a catalog. The current one stays in use until the new one
// works, so a cancelled dialog or a broken file changes nothing.
bool MainWin::useCatalog(const QString &fileName, bool create)
{
	if(create && (mDB != nullptr) && (QFileInfo(fileName) == QFileInfo(mDBName))) {
		QMessageBox::critical(this, tr("New catalog"), tr("This catalog is open and cannot be overwritten."));
		return false;
	}

	DataBase *db = new DataBase();

	db->setFile(fileName);
	if(!db->init() || !(create ? db->create() : db->open())) {
		delete db;
		QMessageBox::critical(this, create ? tr("New catalog") : tr("Open catalog"), tr("The catalog %1 could not be opened.").arg(QDir::toNativeSeparators(fileName)));
		return false;
	}

	DataBase *old = mDB;

	mDB     = db;
	mDBName = fileName;
	mBrowserView->setDataBase(mDB);
	delete old;

	setWindowTitle(QString("%1 - Thumbarium").arg(QFileInfo(fileName).completeBaseName()));
	enableButtons();

	return true;
}

void MainWin::on_btnOpenCatalog_clicked()
{
	const QString fileName = QFileDialog::getOpenFileName(this, tr("Open catalog"), "", tr("Thumbarium catalog (*.thumbarium)"));

	if(!fileName.isEmpty()) useCatalog(fileName, false);
}

void MainWin::on_btnNew_clicked()
{
	QFileDialog dialog(this, tr("New catalog"), "", tr("Thumbarium catalog (*.thumbarium)"));

	// the default suffix makes the dialog ask before overwriting the real name
	dialog.setAcceptMode(QFileDialog::AcceptSave);
	dialog.setDefaultSuffix("thumbarium");

	if(dialog.exec() && !dialog.selectedFiles().isEmpty()) useCatalog(dialog.selectedFiles().constFirst(), true);
}

void MainWin::show()
{
	QMainWindow::show();

	AppSettings settings;

	setWindowState((Qt::WindowStates)settings.value("state", (int)Qt::WindowNoState).toInt());

}

void MainWin::on_btnAddMedia_clicked()
{
	ScanWin *swin = new ScanWin(0, mDB);

	if(swin->exec()) mBrowserView->refresh();

	delete swin;
}

void MainWin::on_btnImport_clicked()
{
	QString filename = QFileDialog::getOpenFileName(this, tr("Select exported CdCat XML File"), "", tr("XML (*.xml)"));
	if(filename.isEmpty()) return;

	setEnabled(false);

	CdCatImporter importer(this, mDB);

	importer.setFile(filename);
	const bool ok = importer.import();
	setEnabled(true);

	if(ok) mBrowserView->refresh();
	else   QMessageBox::critical(this, tr("Import CdCat XML"), tr("The file could not be imported."));
}
