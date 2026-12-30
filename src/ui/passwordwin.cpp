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
		mEncrypt = new QCheckBox(tr("Encrypt pictures and details with a password"));
		layout->addRow(mEncrypt);
		QLabel *open = new QLabel(tr("NOT encrypted: names of media, folders and files, paths and IDs of the drives, sizes, dates (also when a photo was taken) and technical details such as length, resolution, codec and languages. Whoever has the catalog file can read them without the password."));
		open->setObjectName("notEncrypted");
		open->setTextFormat(Qt::PlainText);
		open->setWordWrap(true);
		open->setMargin(6);
		open->setStyleSheet("background: #b3261e; color: white; font-weight: bold;");		// as the hint of the edit mode
		layout->addRow(open);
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

	QString text = tr("Without the password the encrypted part is lost, nobody can recover it.");
	if(mode == NewCatalog) text = tr("Encrypted: all pictures, camera, lens, position of photos, title, author, album, short summaries and all details you enter yourself. This can only be decided now, not later.") + "\n\n" + text;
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
