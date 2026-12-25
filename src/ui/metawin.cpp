// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "metawin.h"

#include "entrydetail.h"
#include "icons.h"

#include <QComboBox>
#include <QCompleter>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>

MetaWin::MetaWin(const QStringList &fields, const QString &name, int files, const SaveFunction &save, QWidget *parent) : QDialog(parent), mOffered(fields), mSave(save)
{
	setWindowTitle(tr("Details"));
	resize(560, 420);

	QLabel *title = new QLabel((files == 1) ? name : tr("%n file(s)", nullptr, files));
	title->setTextFormat(Qt::PlainText);
	title->setWordWrap(true);
	QFont bold = title->font();
	bold.setBold(true);
	title->setFont(bold);

	mTable = new QTableWidget(0, 2);
	mTable->setObjectName("details");
	mTable->setHorizontalHeaderLabels({tr("Field"), tr("Value")});
	mTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Interactive);
	mTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
	mTable->setColumnWidth(0, 190);
	mTable->verticalHeader()->hide();
#ifdef Q_OS_MACOS
	mTable->setShowGrid(false);		// black, and the fields have frames of their own
#endif
	mTable->setSelectionMode(QAbstractItemView::NoSelection);
	mTable->setTabKeyNavigation(false);

	QPushButton *add	= new QPushButton(tr("Add field"));
	QPushButton *remove = new QPushButton(Icons::get("trash-2"), tr("Remove field"));
	add->setObjectName("addField");
	remove->setObjectName("removeField");
	add->setAutoDefault(false);
	remove->setAutoDefault(false);
	connect(add, &QPushButton::clicked, this, [this] {
		addRow(QString(), QString());
		mRows.constLast().name->setFocus();
		mTable->scrollToBottom();
	});
	connect(remove, &QPushButton::clicked, this, &MetaWin::removeRow);
	remove->setFocusPolicy(Qt::NoFocus);		// the row with the focus is meant

	mState = new QLabel;
	mState->setWordWrap(true);
	mButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	connect(mButtons, &QDialogButtonBox::accepted, this, &MetaWin::accept);
	connect(mButtons, &QDialogButtonBox::rejected, this, &MetaWin::reject);

	QLabel *note = new QLabel((files == 1) ? tr("The same field may be there several times, e.g. for several actors. What was read from the file is shown in grey, your own value replaces it. The details are kept in the catalog, the file itself is not changed.")
										   : tr("Only what you change here is changed, everything else stays as it is in each file. The details are kept in the catalog, the files themselves are not changed."));
	note->setWordWrap(true);

	QHBoxLayout *line = new QHBoxLayout;
	line->addWidget(add);
	line->addWidget(remove);
	line->addStretch(1);
	QVBoxLayout *layout = new QVBoxLayout(this);
	layout->addWidget(title);
	layout->addWidget(mTable, 1);
	layout->addLayout(line);
	layout->addWidget(note);
	layout->addWidget(mState);
	layout->addWidget(mButtons);

	setBusy(true, tr("Reading the catalog ..."));
}

void MetaWin::setBusy(bool busy, const QString &text)
{
	mTable->setEnabled(!busy);
	mButtons->button(QDialogButtonBox::Ok)->setEnabled(!busy);
	mState->setText(text);
	mState->setVisible(!text.isEmpty());
}

void MetaWin::addRow(const QString &name, const QString &value, bool varied, const QString &key)
{
	const int row = mTable->rowCount();
	Row		  line;

	line.name = new QComboBox;
	line.name->setEditable(true);
	line.name->addItems(mOffered);
	line.name->setInsertPolicy(QComboBox::NoInsert);
	line.name->completer()->setCaseSensitivity(Qt::CaseInsensitive);
	line.name->setCurrentIndex(-1);
	line.name->setEditText(name);
	line.name->setEnabled(!varied && key.isEmpty());
	line.value = new QLineEdit(value);
	if(varied) line.value->setPlaceholderText(tr("(different values)"));
	line.varied = varied;
	line.key	= key;

	mTable->insertRow(row);
	mTable->setCellWidget(row, 0, line.name);
	mTable->setCellWidget(row, 1, line.value);
	mTable->setRowHeight(row, qMax(line.name->sizeHint().height(), line.value->sizeHint().height()) + 2);
	mRows << line;
}

// The one with the focus, or else the last
void MetaWin::removeRow()
{
	int row = static_cast<int>(mRows.size()) - 1;

	for(int i = 0; i < mRows.size(); i++) if(mRows.at(i).name->hasFocus() || mRows.at(i).name->lineEdit()->hasFocus() || mRows.at(i).value->hasFocus()) row = i;
	if(row < 0) return;
	mRows.removeAt(row);
	mTable->removeRow(row);
}

void MetaWin::setFields(const QList<EntryMeta::Field> &fields, const QList<EntryMeta::Field> &read)
{
	QStringList open = mOffered;		// not filled in yet

	mBefore = fields;
	mTable->setRowCount(0);
	mRows.clear();
	for(const EntryMeta::Field &field : fields) {
		const QString name = EntryDetail::shownName(field.name), key = (name == field.name) ? QString() : field.name;
		open.removeAll(name);
		if(field.varied) addRow(name, QString(), true, key);
		for(const QString &value : field.values) addRow(name, value, false, key);
	}
	for(const EntryMeta::Field &field : read) {
		const QString key = EntryDetail::replacing(field.name), name = EntryDetail::fieldTitle(field.name);
		if(std::any_of(fields.cbegin(), fields.cend(), [&key](const EntryMeta::Field &own) { return own.name == key; })) continue;
		open.removeAll(name);
		addRow(name, QString(), false, key);
		mRows.constLast().value->setPlaceholderText(field.varied ? tr("(different values)") : tr("from the file: %1").arg(EntryDetail::text(field.name, field.values.join(", "))));
	}
	for(const QString &name : std::as_const(open)) addRow(name, QString());
	if(mRows.isEmpty()) addRow(QString(), QString());

	mReady = true;
	setBusy(false, QString());
	for(const Row &row : std::as_const(mRows)) {
		if(!row.value->text().isEmpty()) continue;
		row.value->setFocus();
		break;
	}
}

QList<EntryMeta::Edit> MetaWin::edits() const
{
	QList<EntryMeta::Edit>		result;
	QStringList					names;
	QHash<QString, QStringList> values;
	QSet<QString>				untouched;		// different in the files, and nobody changed that

	for(const Row &row : mRows) {
		const QString name = row.key.isEmpty() ? row.name->currentText().simplified() : row.key, value = row.value->text().trimmed();
		if(row.varied && value.isEmpty()) untouched << name;
		if(name.isEmpty() || value.isEmpty()) continue;
		if(!names.contains(name)) names << name;
		values[name] << value;
	}
	for(const EntryMeta::Field &field : mBefore) {
		if(!names.contains(field.name) && !untouched.contains(field.name)) result << EntryMeta::Edit{field.name, {}, false};
	}
	for(const QString &name : std::as_const(names)) {
		bool same = false;
		for(const EntryMeta::Field &field : mBefore) same = same || ((field.name == name) && !field.varied && (field.values == values.value(name)));
		if(!same) result << EntryMeta::Edit{name, values.value(name), untouched.contains(name)};
	}
	return result;
}

void MetaWin::accept()
{
	if(!mReady || mSaving) return;

	for(const Row &row : std::as_const(mRows)) {
		if(row.value->text().trimmed().isEmpty() || !row.name->currentText().trimmed().isEmpty()) continue;
		QMessageBox::warning(this, windowTitle(), tr("Please enter a field for \"%1\".").arg(row.value->text().replace('<', QChar(0x2039))));
		row.name->setFocus();
		return;
	}

	const QList<EntryMeta::Edit> changes = edits();
	if(changes.isEmpty()) {
		QDialog::accept();
		return;
	}
	mSaving = true;
	setBusy(true, tr("Writing to the catalog ..."));
	mSave(changes, [self = QPointer<MetaWin>(this)](const QString &error) {
		if(self == nullptr) return;
		self->mSaving = false;
		if(error.isEmpty()) {
			self->QDialog::accept();
			return;
		}
		self->setBusy(false, QString());
		QMessageBox::critical(self, self->windowTitle(), error);
	});
}

// What is being written cannot be taken back
void MetaWin::reject()
{
	if(mSaving) return;
	if(mReady && !edits().isEmpty()) {
		QMessageBox box(QMessageBox::Question, windowTitle(), tr("Discard what you entered?"), QMessageBox::Cancel, this);
		QPushButton *discard = box.addButton(tr("Discard"), QMessageBox::DestructiveRole);
		box.setDefaultButton(QMessageBox::Cancel);
		box.exec();
		if(box.clickedButton() != discard) return;
	}
	QDialog::reject();
}
