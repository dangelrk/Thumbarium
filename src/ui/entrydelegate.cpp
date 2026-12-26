// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "entrydelegate.h"

#include "icons.h"

#include <QLocale>
#include <QPainter>
#include <QPixmapCache>

static const int Margin		= 6;
static const int TagPadding = 4;
static const int TagGap		= 3;

QString EntryDelegate::formatDuration(qint64 ms)
{
	const qint64 seconds = ms / 1000;
	const QChar	 zero('0');

	if(seconds < 3600) return QString("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, zero);
	return QString("%1:%2:%3").arg(seconds / 3600).arg(seconds / 60 % 60, 2, 10, zero).arg(seconds % 60, 2, 10, zero);
}

QString EntryDelegate::badge(const EntryModel::Item &item)
{
	if(item.duration > 0) return formatDuration(item.duration);
	if((item.pages > 0) && ((item.type == FileType::GT_DOCUMENT) || (item.type == FileType::GT_COMIC))) return tr("%1 p.", "number of pages").arg(QLocale().toString(item.pages));
	return QString();
}

QFont EntryDelegate::tagFont(const QFont &font)
{
	QFont result = font;

	if(font.pointSizeF() > 0.0) result.setPointSizeF(font.pointSizeF() * 0.85);
	else						result.setPixelSize(qMax(8, font.pixelSize() * 85 / 100));

	return result;
}

// Type and resolution, below them the codecs of picture and sound; all in one line if there is room
int EntryDelegate::tagLines(const QFontMetrics &metrics) const
{
	if(!mShowTags) return 0;

	return (metrics.horizontalAdvance("WEBM1080pMPEG-4E-AC3") + 8 * TagPadding + 3 * TagGap <= mSize) ? 1 : 2;
}

void EntryDelegate::paintTags(QPainter *painter, const QFont &font, QRect line, const QList<Tag> &tags) const
{
	const QFontMetrics metrics(font);
	QList<int>		   widths;
	int				   total = 0;

	for(const Tag &tag : tags) {
		const int width = metrics.horizontalAdvance(tag.text) + 2 * TagPadding;
		if(total + width > line.width()) break;		// no room for the rest
		widths << width;
		total += width + TagGap;
	}

	int x = line.x() + (line.width() - total + TagGap) / 2;
	painter->setFont(font);
	for(int i = 0; i < widths.size(); i++) {
		const QColor color = Tags::color(tags.at(i));
		const QRect	 box(x, line.y(), widths.at(i), line.height() - 2);
		painter->setPen(Qt::NoPen);
		painter->setBrush(color);
		painter->drawRoundedRect(box, 3, 3);
		painter->setPen(Tags::textColor(color));
		painter->drawText(box, Qt::AlignCenter, tags.at(i).text);
		x += widths.at(i) + TagGap;
	}
}

QSize EntryDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const
{
	const QFontMetrics tags(tagFont(option.font));

	return QSize(mSize + 2 * Margin, mSize + 3 * Margin + 2 * option.fontMetrics.height() + tagLines(tags) * (tags.height() + 2) + (mShowPath ? tags.height() : 0));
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
		const QString name = item.isFolder ? Icons::forFolder(item.folderType) : (item.status == EntryRecord::ES_FAILED) ? QString("triangle-alert") : Icons::forFile(item.type);
		const qreal	ratio = painter->device()->devicePixelRatioF();
		const QString key  = QString("entry-%1-%2-%3-%4").arg(name).arg(size).arg(faded.name()).arg(ratio);
		QPixmap		symbol;
		if(!QPixmapCache::find(key, &symbol)) {
			symbol = Icons::pixmap(name, size, faded, ratio);
			QPixmapCache::insert(key, symbol);
		}
		painter->setOpacity(item.isFolder ? 0.8 : 0.5);
		painter->drawPixmap(box.center() - QPoint(size / 2, size / 2), symbol);
		painter->setOpacity(1.0);
	}

	const QString corner = badge(item);
	if(!corner.isEmpty()) {
		QRect badge = option.fontMetrics.boundingRect(corner).adjusted(-4, -1, 4, 1);
		badge.moveBottomRight(picture.bottomRight() - QPoint(3, 3));
		painter->setPen(Qt::NoPen);
		painter->setBrush(QColor(0, 0, 0, 170));
		painter->drawRoundedRect(badge, 3, 3);
		painter->setPen(Qt::white);
		painter->drawText(badge, Qt::AlignCenter, corner);
	}

	const QFont small	  = tagFont(option.font);
	const int	tagHeight = QFontMetrics(small).height() + 2;
	const int	lines	  = tagLines(QFontMetrics(small));
	QRect		tagLine(box.x(), box.bottom() + Margin, mSize, tagHeight);
	if(lines > 0) {
		QList<Tag> first, second;
		const QList<Tag> tags = Tags::of(item);
		for(const Tag &tag : tags) {
			if((lines == 2) && ((tag.group == Tag::Codec) || (tag.group == Tag::Audio))) second << tag;
			else										  first << tag;
		}
		paintTags(painter, small, tagLine, first);
		paintTags(painter, small, tagLine.translated(0, tagHeight), second);
	}

	// two lines, the end stays visible: that is where names differ
	const QRect label(box.x(), box.bottom() + Margin + lines * tagHeight, mSize, 2 * option.fontMetrics.height());
	painter->setPen(text);
	painter->setFont(option.font);
	QString name = item.name;
	if(option.fontMetrics.horizontalAdvance(name) > 2 * mSize - 20) name = option.fontMetrics.elidedText(name, Qt::ElideMiddle, 2 * mSize - 20);
	painter->drawText(label, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWrapAnywhere, name);

	if(mShowPath) {
		// the end tells more than the medium
		const QFontMetrics metrics(small);
		const QRect		   line(box.x(), label.bottom() + 1, mSize, metrics.height());
		painter->setFont(small);
		painter->setOpacity(0.65);
		painter->drawText(line, Qt::AlignHCenter | Qt::AlignTop | Qt::TextSingleLine, metrics.elidedText(index.data(EntryModel::PathRole).toString(), Qt::ElideLeft, mSize));
	}

	painter->restore();
}
