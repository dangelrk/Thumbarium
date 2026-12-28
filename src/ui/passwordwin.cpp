// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "passwordwin.h"

#include "cipher.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

static QLineEdit *passwordEdit(const char *name)
{
	QLineEdit *edit = new QLineEdit;

	edit->setEchoMode(QLineEdit::Password);
	edit->setObjectName(name);

	return edit;
}

PasswordWin::PasswordWin(Mode mode, QWidget *parent) : QDialog(parent), mMode(mode)
{
	setWindowTitle((mode == NewCatalog) ? tr("New catalog") : tr("Change password"));
	setMinimumWidth(460);

	QFormLayout *layout = new QFormLayout(this);
	layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	if(mode == NewCatalog) {
		mEncrypt = new QCheckBox(tr("Encrypt the pictures with a password"));
		layout->addRow(mEncrypt);
		connect(mEncrypt, &QCheckBox::toggled, this, &PasswordWin::check);
	} else {
		mOld = passwordEdit("old");
		layout->addRow(tr("Old password:"), mOld);
		connect(mOld, &QLineEdit::textChanged, this, &PasswordWin::check);
	}
	mFirst	= passwordEdit("first");
	mSecond = passwordEdit("second");
	layout->addRow((mode == NewCatalog) ? tr("Password:") : tr("New password:"), mFirst);
	layout->addRow(tr("Once more:"), mSecond);
	connect(mFirst, &QLineEdit::textChanged, this, &PasswordWin::check);
	connect(mSecond, &QLineEdit::textChanged, this, &PasswordWin::check);

	mProblem = new QLabel;
	layout->addRow(mProblem);

	QString text = tr("Without the password the pictures are lost, nobody can recover them.");
	if(mode == NewCatalog) text = tr("Encrypted are all pictures and what is known about the content: camera, lens and position of photos, title, author, album and short summaries, and all details you enter yourself. Names of files and folders, sizes and dates stay readable, and so do technical details such as the length of films, the size of pictures and languages. This can only be decided now, not later.") + "\n\n" + text;
	else				   text = tr("Older copies of the catalog can still be opened with the old password.") + "\n\n" + text;
	QLabel *note = new QLabel(text);
	note->setWordWrap(true);
	layout->addRow(note);

	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	mOk = buttons->button(QDialogButtonBox::Ok);
	connect(buttons, &QDialogButtonBox::accepted, this, &PasswordWin::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &PasswordWin::reject);
	layout->addRow(buttons);

	check();
}

QString PasswordWin::oldPassword() const
{
	return (mOld != nullptr) ? mOld->text() : QString();
}

QString PasswordWin::password() const
{
	return ((mEncrypt != nullptr) && !mEncrypt->isChecked()) ? QString() : mFirst->text();
}

void PasswordWin::check()
{
	const bool wanted = (mEncrypt == nullptr) || mEncrypt->isChecked();
	QString	   problem;

	mFirst->setEnabled(wanted);
	mSecond->setEnabled(wanted);
	if(wanted) {
		if(mFirst->text().size() < Cipher::MinimumLength) problem = tr("At least %1 characters").arg(Cipher::MinimumLength);
		else if(mFirst->text() != mSecond->text())		  problem = tr("The two passwords differ");
	}
	mProblem->setText(problem);
	mOk->setEnabled(problem.isEmpty() && ((mOld == nullptr) || !mOld->text().isEmpty()));
}
