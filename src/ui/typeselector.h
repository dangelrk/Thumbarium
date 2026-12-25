// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QWidget>

#include "filetype.h"

#include <optional>

class QCheckBox;
class QLabel;
class QLineEdit;
class QTreeWidget;

// Which files go into the catalog: groups with their suffixes, further suffixes
// and all others. A medium can have its own choice or that of the catalog.
class TypeSelector : public QWidget
{
	Q_OBJECT

	public:
		explicit TypeSelector(QWidget *parent = nullptr);

		TypeSelection selection() const;
		void		  setSelection(const TypeSelection &selection);

		// For a medium: "catalog" as long as it has none of its own
		void						 setInherited(const TypeSelection &catalog, const std::optional<TypeSelection> &own);
		std::optional<TypeSelection> ownSelection() const;

	signals:
		void changed();

	private:
		QCheckBox	*mOwn;			// not for the catalog itself
		QWidget		*mChoice;
		QTreeWidget *mTypes;
		QLineEdit	*mFurther;
		QCheckBox	*mOthers;
		QCheckBox	*mUnnamed;
		TypeSelection mCatalog;
};
