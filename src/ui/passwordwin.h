// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QDialog>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;

// Asks for a new password: for a new catalog, where it is optional, or in
// place of the old one
class PasswordWin : public QDialog
{
	Q_OBJECT

	public:
		enum Mode {
			NewCatalog,
			Change,
			Encrypt,		// a catalog that has no password yet
			EncryptAll		// one of which only a part is encrypted, it may get another password
		};

		explicit PasswordWin(Mode mode, QWidget *parent = nullptr);

		QString oldPassword() const;
		QString password() const;		// empty: no encryption

	private slots:
		void check();

	protected:
		void showEvent(QShowEvent *event) override;

	private:
		Mode		 mMode;
		QCheckBox	*mEncrypt = nullptr;
		QLineEdit	*mOld	  = nullptr;
		QLineEdit	*mFirst;
		QLineEdit	*mSecond;
		QLabel		*mProblem;
		QPushButton *mOk;
};
