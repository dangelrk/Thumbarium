// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "namingwin.h"

#include "filmtitle.h"

#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

NamingWin::NamingWin(const FilmNaming &naming, QWidget *parent) : QDialog(parent)
{
	setWindowTitle(tr("Names of films"));
	resize(860, 640);

	const auto label = [](const QString &text) {
		QLabel *result = new QLabel(text);
		result->setWordWrap(true);
		return result;
	};
	const auto edit = [this](const QStringList &lines, const char *name) {
		QPlainTextEdit *result = new QPlainTextEdit(lines.join('\n'));
		result->setObjectName(name);
		result->setTabChangesFocus(true);
		result->setMaximumHeight(result->fontMetrics().lineSpacing() * 4 + 16);
		connect(result, &QPlainTextEdit::textChanged, this, [this] { mTimer->start(); });
		return result;
	};
	mTimer = new QTimer(this);
	mTimer->setSingleShot(true);
	mTimer->setInterval(200);
	connect(mTimer, &QTimer::timeout, this, &NamingWin::refresh);

	mPatterns = edit(naming.patterns(), "patterns");
	mPatterns->setPlaceholderText("{title} ({year}) {rest}");
	mWords = edit(naming.words(), "words");
	mTable = new QTableWidget(0, 4);
	mTable->setObjectName("preview");
	mTable->setHorizontalHeaderLabels({tr("File"), tr("Title"), tr("Year"), tr("Version")});
	mTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
	mTable->setSelectionMode(QAbstractItemView::NoSelection);
	mTable->verticalHeader()->hide();
	mTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
	mTable->setColumnWidth(1, 260);
	mTable->setColumnWidth(2, 60);
	mTable->setColumnWidth(3, 140);
	mResult = label(QString());
	mResult->setObjectName("result");

	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	mOk = buttons->button(QDialogButtonBox::Ok);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

	QVBoxLayout *layout = new QVBoxLayout(this);
	layout->addWidget(label(tr("Duplicate films are found by their title. Thumbarium recognizes it by itself; only if that goes wrong, write here how you name films, one pattern in each line. {title}, {year} and {rest} stand for the parts of a name. What fits to none of them is recognized as before.")));
	layout->addWidget(mPatterns);
	layout->addWidget(label(tr("Words that never belong to a title, one in each line:")));
	layout->addWidget(mWords);
	layout->addWidget(mTable, 1);
	layout->addWidget(mResult);
	layout->addWidget(buttons);
	refresh();
}

void NamingWin::setNames(const QStringList &names)
{
	mNames = names;
	refresh();
}

FilmNaming NamingWin::naming() const
{
	return FilmNaming(mPatterns->toPlainText().split('\n'), mWords->toPlainText().split('\n'));
}

void NamingWin::refresh()
{
	const int		 wrong = FilmNaming::wrong(mPatterns->toPlainText().split('\n'));
	const FilmNaming rules = naming();
	int				 fits  = 0;

	mOk->setEnabled(wrong < 0);
	mTable->setRowCount(static_cast<int>(mNames.size()));
	for(int row = 0; row < mNames.size(); row++) {
		const QString	  &name	 = mNames.at(row);
		const FilmTitle	   title = FilmTitle::of(name, rules);
		FilmNaming::Parts  parts;
		if(rules.match(FilmTitle::bare(name), parts)) fits++;
		const QStringList  texts = {name, title.key.isEmpty() ? QString() : title.title, (title.year == 0) ? QString() : QString::number(title.year), FilmTitle::names(title.marks).join(", ")};
		for(int column = 0; column < texts.size(); column++) {
			QTableWidgetItem *item = mTable->item(row, column);
			if(item == nullptr) mTable->setItem(row, column, item = new QTableWidgetItem);
			item->setText(texts.at(column));
		}
	}
	if(wrong >= 0)						  mResult->setText(tr("Line %1 is no pattern: it needs {title}, and each part only once.").arg(wrong + 1));
	else if(rules.patterns().isEmpty()) mResult->setText(QString());
	else								  mResult->setText(tr("%1 of %2 names fit to a pattern").arg(fits).arg(mNames.size()));
}
