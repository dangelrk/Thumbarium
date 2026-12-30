// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "settingswin.h"

#include "icons.h"
#include "originalfile.h"
#include "typeselector.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>

// A list to choose from, the first one takes over what is inherited. A value of the
// catalog that is not in it is added.
static void fill(QComboBox *box, QList<int> values, const std::optional<int> &current, const QString &inherited, int inheritedValue, const QString &suffix)
{
	if(current && !values.contains(*current)) values << *current;
	std::sort(values.begin(), values.end());

	box->clear();
	box->addItem(inherited.arg(QString::number(inheritedValue) + suffix));
	for(int value : std::as_const(values)) box->addItem(QString::number(value) + suffix, value);
	box->setCurrentIndex(current ? box->findData(*current) : 0);
}

static std::optional<int> chosen(const QComboBox *box)
{
	return box->currentData().isValid() ? std::optional<int>(box->currentData().toInt()) : std::nullopt;
}

SettingsWin::SettingsWin(DataBase *db, QWidget *parent) : QDialog(parent), mDB(db), mBefore(*db->getSettings()), mValues(*db->getSettings())
{
	setWindowTitle(tr("Settings of this catalog"));

	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	connect(buttons, &QDialogButtonBox::accepted, this, &SettingsWin::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &SettingsWin::reject);

	mSelector = new TypeSelector;
	mSelector->setSelection(mValues.selection());
	QLabel *note = new QLabel(tr("Only files of the chosen types go into the catalog, all others are passed over. A medium may have a choice of its own. Changes apply as soon as a medium is refreshed."));
	note->setWordWrap(true);
	QWidget		*choice = new QWidget;
	QVBoxLayout *column = new QVBoxLayout(choice);
	column->addWidget(note);
	column->addWidget(mSelector, 1);

	QTabWidget *tabs = new QTabWidget;
	tabs->addTab(choice, tr("File types"));
	tabs->addTab(createValues(), tr("Previews and fields"));
	tabs->addTab(createMarks(), tr("Recognizing media"));

	QVBoxLayout *layout = new QVBoxLayout(this);
	layout->addWidget(tabs, 1);
	layout->addWidget(buttons);
	resize(720, 560);
}

QWidget *SettingsWin::createMarks()
{
	QLabel *note = new QLabel(tr("Thumbarium puts a small hidden file into the main folder of a medium when it reads or refreshes it. By this file it recognizes a disk that is sometimes connected to this computer and sometimes to a server, and only with it originals on network drives can be changed: the serial number there is that of the share, whatever disk is behind it.") + "\n\n"
								 + tr("If a disk is copied with this file, the copy cannot be told from the original on a network drive. Please delete the file on the copy, it gets its own when the copy is read."));
	note->setWordWrap(true);
	mMarks = new QComboBox;
	mMarks->setObjectName("marks");
	mMarks->addItem(tr("Never"), CatalogSettings::NoMarks);
	mMarks->addItem(tr("Network drives and drives without a serial number"), CatalogSettings::NeededMarks);
	mMarks->addItem(tr("All media that can be written"), CatalogSettings::AllMarks);
	mMarks->setCurrentIndex(mMarks->findData(mValues.marks()));
	mMarkName = new QLineEdit(mValues.markName());
	mMarkName->setObjectName("markName");
	mMarkName->setPlaceholderText(CatalogSettings::defaultMarkName());
	QLabel *hint = new QLabel(tr("The default is %1. You can choose another name; if the field is empty, the default applies.").arg(CatalogSettings::defaultMarkName()));
	hint->setWordWrap(true);
	mMarkName->setToolTip(tr("With a dot at the beginning it is hidden on macOS and Linux as well. Media that have a file already keep it."));

	QWidget		*page = new QWidget;
	QFormLayout *form = new QFormLayout(page);
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	form->addRow(note);
	form->addRow(tr("File on the medium:"), mMarks);
	form->addRow(tr("Its name:"), mMarkName);
	form->addRow(QString(), hint);
	return page;
}

QWidget *SettingsWin::createValues()
{
	mTypes = new QTreeWidget;
	mTypes->setObjectName("types");
	mTypes->setHeaderHidden(true);
	for(FileType::Generic group : FileType::groups()) {
		QTreeWidgetItem *item = new QTreeWidgetItem(mTypes, {FileType::name(group)});
		item->setIcon(0, Icons::get(Icons::forFile(group)));
		item->setData(0, Qt::UserRole, CatalogSettings::key(group));
		item->setData(0, Qt::UserRole + 1, static_cast<int>(group));
		QStringList suffixes = FileType::suffixes(group);
		suffixes.sort();
		for(const QString &suffix : std::as_const(suffixes)) {
			QTreeWidgetItem *child = new QTreeWidgetItem(item, {suffix});
			child->setData(0, Qt::UserRole, suffix);
			child->setData(0, Qt::UserRole + 1, static_cast<int>(group));
		}
	}

	const auto box = [](const char *name) {
		QComboBox *result = new QComboBox;
		result->setObjectName(name);
		return result;
	};
	mThumbSize	 = box("thumbSize");
	mPreviewSize = box("previewSize");
	mFrameSize	 = box("frameSize");
	mFrames		 = box("frames");
	mQuality	 = box("quality");
	mOwnFields	 = new QCheckBox(tr("Own fields for this suffix"));
	mFields		 = new QPlainTextEdit;
	mFields->setObjectName("fields");
	mFields->setToolTip(tr("These fields are offered when you enter details for a file, one in each line."));
	mFields->setTabChangesFocus(true);

	QLabel *note = new QLabel(tr("The longest side is given. Larger previews make the catalog file larger. A suffix may have other values than its group; these are shown in bold."));
	note->setWordWrap(true);

	QWidget *right = new QWidget;
	mForm = new QFormLayout(right);
	mForm->setContentsMargins(0, 0, 0, 0);
	mForm->addRow(tr("Thumbnails:"), mThumbSize);
	mForm->addRow(tr("Previews:"), mPreviewSize);
	mForm->addRow(tr("Film pictures:"), mFrameSize);
	mForm->addRow(tr("Pictures per film:"), mFrames);
	mForm->addRow(tr("JPEG quality:"), mQuality);
	mForm->addRow(QString(), mOwnFields);
	mForm->addRow(tr("Fields for details:"), mFields);
	mForm->addRow(note);
	QPushButton *shrink = new QPushButton(tr("Make larger pictures in the catalog smaller ..."));
	shrink->setObjectName("shrinkAll");
	shrink->setAutoDefault(false);
	QSqlQuery query = mDB->newQuery();
	shrink->setEnabled(query.exec("SELECT 1 FROM Preview LIMIT 1") && query.next());
	query.finish();
	connect(shrink, &QPushButton::clicked, this, &SettingsWin::shrinkAll);
	mForm->addRow(shrink);

	QWidget		*page	= new QWidget;
	QHBoxLayout *layout = new QHBoxLayout(page);
	layout->addWidget(mTypes, 1);
	layout->addWidget(right, 2);

	connect(mOwnFields, &QCheckBox::toggled, mFields, &QWidget::setEnabled);
	connect(mTypes, &QTreeWidget::currentItemChanged, this, [this] {
		takeType();
		showType();
	});
	mTypes->setCurrentItem(mTypes->topLevelItem(0));
	markTypes();

	return page;
}

void SettingsWin::showType()
{
	const QTreeWidgetItem *item = mTypes->currentItem();

	mKey.clear();
	if(item == nullptr) return;

	const FileType::Generic		  group		= static_cast<FileType::Generic>(item->data(0, Qt::UserRole + 1).toInt());
	const QString				  key		= item->data(0, Qt::UserRole).toString();
	const bool					  suffix	= (item->parent() != nullptr);
	const int					  uses		= CatalogSettings::uses(group);
	const CatalogSettings::Values values	= mValues.values(key);
	const MediaSettings			  above		= suffix ? mValues.media(group) : CatalogSettings::defaults(group);
	const QString				  inherited = suffix ? tr("Like the group (%1)") : tr("Default (%1)");

	fill(mThumbSize, {128, 160, 192, 256, 320, 384, 512}, values.thumbSize, inherited, above.thumbSize, tr(" pixels"));
	fill(mPreviewSize, {480, 640, 800, 1024, 1280, 1600, 1920, 2560, 3840}, values.previewSize, inherited, above.previewSize, tr(" pixels"));
	fill(mFrameSize, {240, 320, 480, 640, 800, 960, 1280, 1920}, values.frameSize, inherited, above.frameSize, tr(" pixels"));
	fill(mFrames, {1, 5, 10, 15, 20, 25, 30, 40, 50, 75, 100}, values.framesPerVideo, inherited, above.framesPerVideo, QString());
	fill(mQuality, {30, 40, 50, 60, 70, 80, 90, 100}, values.quality, inherited, above.quality, " %");

	const auto show = [this](QWidget *widget, bool visible) {
		widget->setVisible(visible);
		if(mForm->labelForField(widget) != nullptr) mForm->labelForField(widget)->setVisible(visible);
	};
	show(mThumbSize, uses & CatalogSettings::Thumb);
	show(mPreviewSize, uses & CatalogSettings::Preview);
	show(mFrameSize, uses & CatalogSettings::Frames);
	show(mFrames, uses & CatalogSettings::Frames);
	show(mQuality, uses & CatalogSettings::Quality);

	show(mOwnFields, suffix);
	mOwnFields->setChecked(!suffix || values.fields);
	mFields->setEnabled(mOwnFields->isChecked());
	mFields->setPlainText((values.fields ? *values.fields : mValues.values(CatalogSettings::key(group)).fields.value_or(QStringList())).join('\n'));
	mKey = key;
}

void SettingsWin::takeType()
{
	if(mKey.isEmpty()) return;

	CatalogSettings::Values values;
	values.thumbSize	  = chosen(mThumbSize);
	values.previewSize	  = chosen(mPreviewSize);
	values.frameSize	  = chosen(mFrameSize);
	values.framesPerVideo = chosen(mFrames);
	values.quality		  = chosen(mQuality);
	if(mOwnFields->isChecked()) {
		QStringList		  fields;
		const QStringList lines = mFields->toPlainText().split('\n');
		for(const QString &line : lines) {
			const QString name = line.simplified();
			if(!name.isEmpty() && !fields.contains(name, Qt::CaseInsensitive)) fields << name;
		}
		values.fields = fields;
	}
	mValues.setValues(mKey, values);
	markTypes();
}

// Suffixes with something of their own can be found
void SettingsWin::markTypes()
{
	for(int i = 0; i < mTypes->topLevelItemCount(); i++) {
		QTreeWidgetItem *group = mTypes->topLevelItem(i);
		for(int k = 0; k < group->childCount(); k++) {
			QFont font = mTypes->font();
			font.setBold(!mValues.values(group->child(k)->data(0, Qt::UserRole).toString()).isEmpty());
			group->child(k)->setFont(0, font);
		}
	}
}

// For whoever said no before, or stopped it
void SettingsWin::shrinkAll()
{
	QMessageBox box(QMessageBox::Question, windowTitle(), tr("Make all pictures in the catalog smaller that are larger or of better quality than these settings say?"), QMessageBox::Yes | QMessageBox::Cancel, this);
	box.setInformativeText(tr("Films keep only as many pictures as set, except for those where you chose the pictures yourself. The medium is not needed. This cannot be undone: larger or more pictures have to be read from the medium again."));
	box.setDefaultButton(QMessageBox::Cancel);
	if(box.exec() != QMessageBox::Yes) return;
	mShrink = All;
	accept();
	if(result() != QDialog::Accepted) mShrink = Nothing;
}

void SettingsWin::accept()
{
	takeType();
	mValues.setSelection(mSelector->selection());
	const QString problem = mMarkName->text().trimmed().isEmpty() ? QString() : OriginalFile::nameProblem(mMarkName->text());
	if(!problem.isEmpty()) {
		QMessageBox::warning(this, windowTitle(), problem);
		return;
	}
	mValues.setMarks(static_cast<CatalogSettings::Marks>(mMarks->currentData().toInt()));
	mValues.setMarkName(mMarkName->text());

	*mDB->getSettings() = mValues;
	const bool saved = mDB->beginTransaction() && mValues.save(mDB) && ((mValues.selection() == mBefore.selection()) || CatalogSettings::selectionChanged(mDB)) && mDB->commit();
	if(!saved) {
		mDB->rollback();
		*mDB->getSettings() = mBefore;
		QMessageBox::critical(this, windowTitle(), tr("The settings could not be saved."));
		return;
	}

	int changes = 0;
	for(FileType::Generic group : FileType::groups()) {
		changes |= mValues.changes(mBefore, QString(), group);
		for(const QString &suffix : FileType::suffixes(group)) changes |= mValues.changes(mBefore, '.' + suffix, group);
	}
	if(mShrink == All) changes &= ~CatalogSettings::Smaller;		// was asked for already
	QSqlQuery query = mDB->newQuery();
	const bool filled = query.exec("SELECT 1 FROM Entry LIMIT 1") && query.next();
	query.finish();		// others could not write while the question is open
	if((changes != 0) && filled) {
		QStringList text;
		if(changes & CatalogSettings::Smaller) text << tr("Smaller or fewer pictures are made right away from those in the catalog, without the medium. This cannot be undone: larger ones have to be read from the medium again.");
		if(changes & CatalogSettings::Larger) text << tr("For larger or more pictures the files are read again when their medium is refreshed, or with \"Continue\" in the status bar. They keep the pictures they have until then.");
		text << tr("Otherwise the settings apply to files read from now on.");
		QMessageBox box(QMessageBox::Question, windowTitle(), tr("Shall the new settings apply to the files that are already in the catalog as well?"), QMessageBox::Yes | QMessageBox::No, this);
		box.setInformativeText(text.join("\n\n"));
		box.setDefaultButton(QMessageBox::No);
		if(box.exec() == QMessageBox::Yes) {
			mOutdated = (changes & CatalogSettings::Larger) != 0;
			if(changes & CatalogSettings::Smaller) mShrink = Changed;
		}
	}
	QDialog::accept();
}
