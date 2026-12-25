// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QDialog>

#include "entrymeta.h"

#include <functional>

class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QTableWidget;

// Details of one or several files. It closes only when they are in the catalog, so
// that nothing that was entered can get lost.
class MetaWin : public QDialog
{
	Q_OBJECT

	public:
		// Calls "done" later, with an empty text if everything was written
		typedef std::function<void(const QString &error)>										  DoneFunction;
		typedef std::function<void(const QList<EntryMeta::Edit> &edits, const DoneFunction &done)> SaveFunction;

		// "fields" are offered, "name" is that of a single file
		MetaWin(const QStringList &fields, const QString &name, int files, const SaveFunction &save, QWidget *parent = nullptr);

		// what is in the catalog; "read" was in the files, see EntryDetail::values()
		void setFields(const QList<EntryMeta::Field> &fields, const QList<EntryMeta::Field> &read = {});
		QList<EntryMeta::Edit> edits() const;

		void accept() override;
		void reject() override;

	private:
		struct Row {
			QComboBox *name	  = nullptr;
			QLineEdit *value  = nullptr;
			bool	   varied = false;
			QString	   key;				// replaces something out of the file
		};

		QStringList				mOffered;
		QList<EntryMeta::Field> mBefore;
		SaveFunction			mSave;
		QTableWidget		   *mTable;
		QLabel				   *mState;
		QDialogButtonBox	   *mButtons;
		QList<Row>				mRows;
		bool					mReady	= false;
		bool					mSaving = false;

		void addRow(const QString &name, const QString &value, bool varied = false, const QString &key = QString());
		void removeRow();
		void setBusy(bool busy, const QString &text);
};
