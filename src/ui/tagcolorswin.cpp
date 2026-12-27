// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "tagcolorswin.h"

#include <QAction>
#include <QColorDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

TagColorsWin::TagColorsWin(const QList<Tag> &used, QWidget *parent) : QDialog(parent)
{
	setWindowTitle(tr("Colours of the tags"));

	QList<Tag> tags = Tags::common();
	for(const Tag &tag : used) {
		if(!tags.contains(tag)) tags << tag;
	}

	QVBoxLayout *layout = new QVBoxLayout(this);
	QLabel		*note	= new QLabel(tr("Click a tag to change its colour, right-click for the default. The colours apply to all catalogs."));
	note->setWordWrap(true);
	layout->addWidget(note);

	const QStringList titles = {tr("File type"), tr("Codec"), tr("Resolution"), tr("Sound of films"), tr("Version of films")};
	for(int group = Tag::Type; group <= Tag::Version; group++) {
		QGroupBox	*box  = new QGroupBox(titles.at(group));
		QGridLayout *grid = new QGridLayout(box);
		int			 count = 0;
		for(const Tag &tag : std::as_const(tags)) {
			if(tag.group != group) continue;
			QPushButton *button = new QPushButton(tag.text);
			QAction		*reset	= new QAction(tr("Default colour"), button);
			button->setAutoDefault(false);
			button->setContextMenuPolicy(Qt::ActionsContextMenu);
			button->addAction(reset);
			connect(button, &QPushButton::clicked, this, [this, tag] { choose(tag); });
			connect(reset, &QAction::triggered, this, [this, tag] { Tags::setColor(tag, QColor()); update(); });
			grid->addWidget(button, count / 8, count % 8);
			mButtons.append({tag, button});
			count++;
		}
		layout->addWidget(box);
	}

	QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
	QPushButton		 *all	  = buttons->addButton(tr("All default colours"), QDialogButtonBox::ResetRole);
	connect(all, &QPushButton::clicked, this, [this] {
		for(const auto &entry : std::as_const(mButtons)) Tags::setColor(entry.first, QColor());
		update();
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &TagColorsWin::reject);
	layout->addWidget(buttons);

	update();
}

void TagColorsWin::choose(const Tag &tag)
{
	const QColor color = QColorDialog::getColor(Tags::color(tag), this, tr("Colour of \"%1\"").arg(tag.text));

	if(!color.isValid()) return;
	Tags::setColor(tag, color);
	update();
}

void TagColorsWin::update()
{
	for(const auto &entry : std::as_const(mButtons)) {
		const QColor color = Tags::color(entry.first);
		entry.second->setStyleSheet(QString("QPushButton { background-color: %1; color: %2; border: none; border-radius: 4px; padding: 5px 10px; } QPushButton:hover { background-color: %3; }")
										.arg(color.name(), Tags::textColor(color).name(), color.lighter(115).name()));
	}
	emit changed();
}
