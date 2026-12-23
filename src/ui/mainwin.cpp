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

void MainWin::on_btnOpenCatalog_clicked()
{
	disableButtons();

	mDBName = QFileDialog::getOpenFileName(this, tr("Select Database File"), "", tr("Thumbarium catalog (*.thumbarium)"));
	if(!QFile::exists(mDBName)) return;

	if(mDB == nullptr) {
		mDB = new DataBase();
		if(!mDB->init()) return;
	}
	if(!mDB->isValid()) return;
	if(mDB->isOpen()) mDB->close();

	mDB->setFile(mDBName);
	if(!mDB->open()) return;

	mBrowserView->setDataBase(mDB);
	enableButtons();
}

void MainWin::on_btnNew_clicked()
{
	disableButtons();
	mDBName = QFileDialog::getSaveFileName(this, tr("Create Database File"), "", tr("Thumbarium catalog (*.thumbarium)"));

	if(mDB == nullptr) {
		mDB = new DataBase();
		if(!mDB->init()) return;
	}

	if(!mDB->isValid()) return;
	if(mDB->isOpen()) mDB->close();

	mDB->setFile(mDBName);
	if(!mDB->create()) return;

	mBrowserView->setDataBase(mDB);
	enableButtons();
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
	if(!QFile::exists(mDBName)) return;

	setEnabled(false);

	CdCatImporter importer(this, mDB);

	importer.setFile(filename);
	if(importer.import()) mBrowserView->refresh();

	setEnabled(true);
}
