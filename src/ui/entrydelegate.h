// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QStyledItemDelegate>

#include "tags.h"

// Draws a file as thumbnail with name and tags; films show their length
class EntryDelegate : public QStyledItemDelegate
{
	Q_OBJECT

	public:
		using QStyledItemDelegate::QStyledItemDelegate;

		void setThumbSize(int size) { mSize = size; }
		int	 thumbSize() const { return mSize; }
		void setShowTags(bool show) { mShowTags = show; }
		void setShowPath(bool show) { mShowPath = show; }		// of the found files
		bool showsPath() const { return mShowPath; }

		void  paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
		QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

		static QString formatDuration(qint64 ms);

	private:
		int	 mSize	   = 160;
		bool mShowTags = true;
		bool mShowPath = false;

		static QFont tagFont(const QFont &font);
		int			 tagLines(const QFontMetrics &metrics) const;
		void		 paintTags(QPainter *painter, const QFont &font, QRect line, const QList<Tag> &tags) const;
};
