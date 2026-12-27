// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "entrydelegate.h"

#include "icons.h"

#include <QLocale>
#include <QPainter>
#include <QPixmapCache>
#include <QtMath>

#include <cmath>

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
	if((item.files > 0) && (item.type == FileType::GT_AUDIO)) return tr("%n track(s)", nullptr, item.files);
	if(item.files > 0) return tr("%n episode(s)", nullptr, item.files);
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

// A star for the best copy, a question mark if it may be another film, "not equal" if somebody says so
void EntryDelegate::paintMark(QPainter *painter, const QFont &font, const QRect &box, const QString &text)
{
	const bool best = text.isEmpty();

	painter->setPen(Qt::NoPen);
	painter->setBrush(best ? QColor(0x1f, 0x8a, 0x5b) : QColor(0xb3, 0x6b, 0x00));
	painter->drawRoundedRect(box, 4, 4);
	if(best) {
		QPolygonF star;
		for(int i = 0; i < 10; i++) {
			const double angle = i * M_PI / 5.0, radius = box.width() * ((i % 2 == 0) ? 0.4 : 0.17);
			star << QRectF(box).center() + QPointF(std::sin(angle) * radius, -std::cos(angle) * radius);
		}
		painter->setBrush(Qt::white);
		painter->drawPolygon(star);
	} else {
		QFont bold = font;
		bold.setBold(true);
		painter->setFont(bold);
		painter->setPen(Qt::white);
		painter->drawText(box, Qt::AlignCenter, text);
		painter->setFont(font);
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

	// films that belong together, up to the next tile
	if(item.shaded) {
		QColor color = option.palette.color(QPalette::Text);
		color.setAlpha(28);
		painter->fillRect(option.rect, color);
	}

	if(selected || (option.state & QStyle::State_MouseOver)) {
		QColor color = option.palette.color(QPalette::Highlight);
		if(!selected) color.setAlpha(50);
		painter->setPen(Qt::NoPen);
		painter->setBrush(color);
		painter->drawRoundedRect(cell, 5, 5);
	}

	const QColor text = option.palette.color(selected ? QPalette::HighlightedText : QPalette::Text);

	const bool offline = index.data(EntryModel::OfflineRole).toBool();		// nothing can be done with it now

	QRect picture = box;
	if(!thumb.isNull()) {
		QSize size = thumb.size();
		if((size.width() > mSize) || (size.height() > mSize)) size.scale(mSize, mSize, Qt::KeepAspectRatio);
		picture = QRect(QPoint(0, 0), size);
		picture.moveCenter(box.center());
		if(offline) painter->setOpacity(0.4);
		painter->drawPixmap(picture, thumb);
		painter->setOpacity(1.0);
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
		painter->setOpacity(offline ? 0.2 : item.isFolder ? 0.8 : 0.5);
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

	if(item.best || (item.level == Duplicates::Possible)) paintMark(painter, option.font, QRect(picture.topLeft() + QPoint(3, 3), QSize(20, 20)), item.apart ? QString(QChar(0x2260)) : item.best ? QString() : QString("?"));

	const QFont small	  = tagFont(option.font);
	const int	tagHeight = QFontMetrics(small).height() + 2;
	const int	lines	  = tagLines(QFontMetrics(small));
	QRect		tagLine(box.x(), box.bottom() + Margin, mSize, tagHeight);
	if(lines > 0) {
		QList<Tag> first, second;
		QList<Tag> tags = Tags::of(item) + Tags::versions(item);
		if(!item.missing.isEmpty()) tags.prepend(Tag{Tag::Version, tr("%n missing", nullptr, static_cast<int>(item.missing.size()))});
		for(const Tag &tag : tags) {
			if((lines == 2) && ((tag.group == Tag::Codec) || (tag.group == Tag::Audio))) second << tag;
			else										  first << tag;
		}
		paintTags(painter, small, tagLine, first);
		paintTags(painter, small, tagLine.translated(0, tagHeight), second);
	}

	// two lines, the end stays visible: that is where names differ
	const QRect label(box.x(), box.bottom() + Margin + lines * tagHeight, mSize, 2 * option.fontMetrics.height());
	if(offline) painter->setOpacity(0.55);
	painter->setPen(text);
	painter->setFont(option.font);
	QString name = item.name;
	if(option.fontMetrics.horizontalAdvance(name) > 2 * mSize - 20) name = option.fontMetrics.elidedText(name, Qt::ElideMiddle, 2 * mSize - 20);
	painter->drawText(label, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWrapAnywhere, name);

	if(mShowPath) {
		// the end tells more than the medium, but not if it is there several times
		const QFontMetrics metrics(small);
		const QRect		   line(box.x(), label.bottom() + 1, mSize, metrics.height());
		painter->setFont(small);
		painter->setOpacity(0.65);
		painter->drawText(line, Qt::AlignHCenter | Qt::AlignTop | Qt::TextSingleLine, metrics.elidedText(index.data(EntryModel::PathRole).toString(), (item.group != 0) ? Qt::ElideMiddle : Qt::ElideLeft, mSize));
	}

	painter->restore();
}
