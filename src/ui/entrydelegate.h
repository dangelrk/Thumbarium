// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QStyledItemDelegate>

// Draws a file as thumbnail with name; films show their length
class EntryDelegate : public QStyledItemDelegate
{
	Q_OBJECT

	public:
		using QStyledItemDelegate::QStyledItemDelegate;

		void setThumbSize(int size) { mSize = size; }
		int	 thumbSize() const { return mSize; }

		void  paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
		QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

		static QString formatDuration(qint64 ms);

	private:
		int mSize = 160;
};
