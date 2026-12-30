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
	setWindowTitle((mode == NewCatalog) ? tr("New catalog") : (mode == Change) ? tr("Change password") : tr("Encrypt catalog"));
	setMinimumWidth(460);

	QFormLayout *layout = new QFormLayout(this);
	layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	if(mode == NewCatalog) {
		mEncrypt = new QCheckBox(tr("Encrypt the whole catalog with a password"));
		layout->addRow(mEncrypt);
		connect(mEncrypt, &QCheckBox::toggled, this, &PasswordWin::check);
	} else if(mode != Encrypt) {
		mOld = passwordEdit("old");
		layout->addRow((mode == Change) ? tr("Old password:") : tr("Present password:"), mOld);
		connect(mOld, &QLineEdit::textChanged, this, &PasswordWin::check);
	}
	mFirst	= passwordEdit("first");
	mSecond = passwordEdit("second");
	layout->addRow((mOld == nullptr) ? tr("Password:") : tr("New password:"), mFirst);
	layout->addRow(tr("Once more:"), mSecond);
	connect(mFirst, &QLineEdit::textChanged, this, &PasswordWin::check);
	connect(mSecond, &QLineEdit::textChanged, this, &PasswordWin::check);

	mProblem = new QLabel;
	layout->addRow(mProblem);

	QStringList text;
	if(mode != Change) text << tr("Everything is encrypted: pictures, names of files, folders and media, and all details. Only the name and the size of the catalog file can be seen.");
	if(mode == Encrypt || mode == EncryptAll) text << tr("Thumbarium writes a new file and opens it then. The catalog you have now stays as it is until you delete it yourself.");
	if(mode == Change) text << tr("The catalog is written once more, a large one takes a while. Older copies of it can still be opened with the old password.");
	text << tr("Without the password everything is lost, nobody can recover it.");
	if(mode != Change) text << tr("Thumbarium 0.6 and older versions cannot open such a catalog.");
	QLabel *note = new QLabel(text.join("\n\n"));
	note->setWordWrap(true);
	layout->addRow(note);

	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	mOk = buttons->button(QDialogButtonBox::Ok);
	connect(buttons, &QDialogButtonBox::accepted, this, &PasswordWin::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &PasswordWin::reject);
	layout->addRow(buttons);

	check();
}

// The first size of a window does not consider how high long texts get: they would be cut off
void PasswordWin::showEvent(QShowEvent *event)
{
	const int needed = layout()->totalHeightForWidth(width());

	QDialog::showEvent(event);
	setMinimumSize(width(), needed);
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
