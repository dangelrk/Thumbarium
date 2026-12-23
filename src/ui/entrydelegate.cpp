// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "entrydelegate.h"

#include "entrymodel.h"
#include "icons.h"

#include <QPainter>
#include <QPixmapCache>

static const int Margin = 6;

QString EntryDelegate::formatDuration(qint64 ms)
{
	const qint64 seconds = ms / 1000;
	const QChar	 zero('0');

	if(seconds < 3600) return QString("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, zero);
	return QString("%1:%2:%3").arg(seconds / 3600).arg(seconds / 60 % 60, 2, 10, zero).arg(seconds % 60, 2, 10, zero);
}

QSize EntryDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const
{
	return QSize(mSize + 2 * Margin, mSize + 3 * Margin + 2 * option.fontMetrics.height());
}

void EntryDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
	const EntryModel::Item item		= index.data(EntryModel::ItemRole).value<EntryModel::Item>();
	const QPixmap		   thumb	= index.data(Qt::DecorationRole).value<QPixmap>();
	const bool			   selected = option.state & QStyle::State_Selected;
	const QRect			   cell		= option.rect.adjusted(2, 2, -2, -2);
	const QRect			   box(option.rect.x() + Margin, option.rect.y() + Margin, mSize, mSize);

	painter->save();
	painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);

	if(selected || (option.state & QStyle::State_MouseOver)) {
		QColor color = option.palette.color(QPalette::Highlight);
		if(!selected) color.setAlpha(50);
		painter->setPen(Qt::NoPen);
		painter->setBrush(color);
		painter->drawRoundedRect(cell, 5, 5);
	}

	const QColor text = option.palette.color(selected ? QPalette::HighlightedText : QPalette::Text);

	QRect picture = box;
	if(!thumb.isNull()) {
		QSize size = thumb.size();
		if((size.width() > mSize) || (size.height() > mSize)) size.scale(mSize, mSize, Qt::KeepAspectRatio);
		picture = QRect(QPoint(0, 0), size);
		picture.moveCenter(box.center());
		painter->drawPixmap(picture, thumb);
	} else {
		QColor		faded = text;
		const int	size  = qMin(mSize / 2, 64);
		const QString name = (item.status == EntryRecord::ES_FAILED) ? QString("triangle-alert") : Icons::forFile(item.type);
		const qreal	ratio = painter->device()->devicePixelRatioF();
		const QString key  = QString("entry-%1-%2-%3-%4").arg(name).arg(size).arg(faded.name()).arg(ratio);
		QPixmap		symbol;
		if(!QPixmapCache::find(key, &symbol)) {
			symbol = Icons::pixmap(name, size, faded, ratio);
			QPixmapCache::insert(key, symbol);
		}
		painter->setOpacity(0.5);
		painter->drawPixmap(box.center() - QPoint(size / 2, size / 2), symbol);
		painter->setOpacity(1.0);
	}

	if(item.duration > 0) {
		const QString label = formatDuration(item.duration);
		QRect		  badge = option.fontMetrics.boundingRect(label).adjusted(-4, -1, 4, 1);
		badge.moveBottomRight(picture.bottomRight() - QPoint(3, 3));
		painter->setPen(Qt::NoPen);
		painter->setBrush(QColor(0, 0, 0, 170));
		painter->drawRoundedRect(badge, 3, 3);
		painter->setPen(Qt::white);
		painter->drawText(badge, Qt::AlignCenter, label);
	}

	// two lines, the end stays visible: that is where names differ
	const QRect label(box.x(), box.bottom() + Margin, mSize, 2 * option.fontMetrics.height());
	painter->setPen(text);
	painter->setFont(option.font);
	QString name = item.name;
	if(option.fontMetrics.horizontalAdvance(name) > 2 * mSize - 20) name = option.fontMetrics.elidedText(name, Qt::ElideMiddle, 2 * mSize - 20);
	painter->drawText(label, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWrapAnywhere, name);

	painter->restore();
}
