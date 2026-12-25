// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "typeselector.h"

#include "icons.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QTreeWidget>
#include <QVBoxLayout>

TypeSelector::TypeSelector(QWidget *parent) : QWidget(parent)
{
	mOwn = new QCheckBox(tr("Own choice for this medium"));
	mOwn->setObjectName("ownTypes");
	mOwn->hide();

	mTypes = new QTreeWidget;
	mTypes->setObjectName("typeChoice");
	mTypes->setHeaderHidden(true);
	for(FileType::Generic group : FileType::groups()) {
		QTreeWidgetItem *item = new QTreeWidgetItem(mTypes, {FileType::name(group)});
		item->setIcon(0, Icons::get(Icons::forFile(group)));
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable | Qt::ItemIsAutoTristate);
		QStringList suffixes = FileType::suffixes(group);
		suffixes.sort();
		for(const QString &suffix : std::as_const(suffixes)) {
			QTreeWidgetItem *child = new QTreeWidgetItem(item, {suffix});
			child->setFlags(child->flags() | Qt::ItemIsUserCheckable);
			child->setCheckState(0, Qt::Unchecked);
		}
	}

	mFurther = new QLineEdit;
	mFurther->setObjectName("furtherTypes");
	mFurther->setPlaceholderText(tr("e.g. iso exe"));
	mFurther->setToolTip(tr("Of these files only name, size and date go into the catalog."));
	mOthers = new QCheckBox(tr("All other files (only their names)"));
	mOthers->setObjectName("otherTypes");
	mUnnamed = new QCheckBox(tr("Look into files without a suffix"));
	mUnnamed->setObjectName("unnamedTypes");
	mUnnamed->setToolTip(tr("Their content tells what they are, common for files from an Amiga."));

	mChoice = new QWidget;
	QFormLayout *choice = new QFormLayout(mChoice);
	choice->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);		// as on other systems, macOS keeps them narrow
	choice->setContentsMargins(0, 0, 0, 4);		// the style of macOS draws check boxes beyond their place
	choice->addRow(mTypes);
	choice->addRow(tr("Further suffixes:"), mFurther);
	choice->addRow(mOthers);
	choice->addRow(mUnnamed);

	QVBoxLayout *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->addWidget(mOwn);
	layout->addWidget(mChoice, 1);

	connect(mTypes, &QTreeWidget::itemChanged, this, &TypeSelector::changed);
	connect(mFurther, &QLineEdit::textChanged, this, &TypeSelector::changed);
	connect(mOthers, &QCheckBox::toggled, this, &TypeSelector::changed);
	connect(mUnnamed, &QCheckBox::toggled, this, &TypeSelector::changed);
	connect(mOwn, &QCheckBox::toggled, this, [this](bool own) {
		mChoice->setEnabled(own);
		if(!own) setSelection(mCatalog);
		emit changed();
	});
}

TypeSelection TypeSelector::selection() const
{
	TypeSelection result;
	QSet<QString> suffixes;

	for(int i = 0; i < mTypes->topLevelItemCount(); i++) {
		const QTreeWidgetItem *group = mTypes->topLevelItem(i);
		for(int k = 0; k < group->childCount(); k++) if(group->child(k)->checkState(0) == Qt::Checked) suffixes << group->child(k)->text(0);
	}
	// "*.iso, exe" as well
	const QStringList further = mFurther->text().toLower().split(QRegularExpression("[\\s,;*?]+"), Qt::SkipEmptyParts);
	for(const QString &text : further) {
		const QString suffix = FileType::suffix('.' + text);
		if(!suffix.isEmpty()) suffixes << suffix;
	}
	result.setSuffixes(suffixes);
	result.setOthers(mOthers->isChecked());
	result.setUnnamed(mUnnamed->isChecked());
	return result;
}

void TypeSelector::setSelection(const TypeSelection &selection)
{
	{
		const QSignalBlocker block(this);
		QStringList			 further;
		for(int i = 0; i < mTypes->topLevelItemCount(); i++) {
			QTreeWidgetItem *group = mTypes->topLevelItem(i);
			for(int k = 0; k < group->childCount(); k++) group->child(k)->setCheckState(0, selection.suffixes().contains(group->child(k)->text(0)) ? Qt::Checked : Qt::Unchecked);
		}
		for(const QString &suffix : selection.suffixes()) if(FileType::fromSuffix(suffix) == FileType::GT_UNKNOWN) further << suffix;
		further.sort();
		mFurther->setText(further.join(' '));
		mOthers->setChecked(selection.others());
		mUnnamed->setChecked(selection.unnamed());
	}
	emit changed();
}

void TypeSelector::setInherited(const TypeSelection &catalog, const std::optional<TypeSelection> &own)
{
	mCatalog = catalog;
	mOwn->show();
	mOwn->setChecked(own.has_value());
	mChoice->setEnabled(own.has_value());
	setSelection(own.value_or(catalog));
}

std::optional<TypeSelection> TypeSelector::ownSelection() const
{
	return mOwn->isChecked() ? std::optional<TypeSelection>(selection()) : std::nullopt;
}
