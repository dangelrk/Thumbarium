// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "fontsheet.h"

#include <QHash>
#include <QStringDecoder>
#include <QtEndian>

#include <cmath>

extern "C" {
#include <mupdf/fitz.h>
}

static const qsizetype LargestFont = 256 * 1024 * 1024;		// unpacked
static const int	   MostGlyphs  = 60;					// of a font without letters

static quint16 number16(const QByteArray &data, qsizetype at)
{
	return ((at < 0) || (at + 2 > data.size())) ? 0 : qFromBigEndian<quint16>(data.constData() + at);
}

static quint32 number32(const QByteArray &data, qsizetype at)
{
	return ((at < 0) || (at + 4 > data.size())) ? 0 : qFromBigEndian<quint32>(data.constData() + at);
}

static void put(QByteArray &data, qsizetype at, quint32 value, int bytes)
{
	for(int i = 0; i < bytes; i++) data[at + i] = static_cast<char>(value >> (8 * (bytes - 1 - i)));
}

QByteArray FontSheet::unpacked(const QByteArray &data)
{
	if(!data.startsWith("wOFF")) return data;

	const int count = number16(data, 12);
	if((count == 0) || (44 + count * 20LL > data.size())) return QByteArray();

	QByteArray result(12 + count * 16, '\0');
	int		   power = 1, shift = 0;
	for(; power * 2 <= count; power *= 2) shift++;
	put(result, 0, number32(data, 4), 4);
	put(result, 4, static_cast<quint32>(count), 2);
	put(result, 6, static_cast<quint32>(power * 16), 2);
	put(result, 8, static_cast<quint32>(shift), 2);
	put(result, 10, static_cast<quint32>((count - power) * 16), 2);
	for(int i = 0; i < count; i++) {
		const qsizetype entry = 44 + i * 20LL;
		const qint64	at = number32(data, entry + 4), packed = number32(data, entry + 8), size = number32(data, entry + 12);
		if((at + packed > data.size()) || (packed > size) || (result.size() + size > LargestFont)) return QByteArray();

		QByteArray table = data.mid(at, packed);
		if(packed < size) {
			QByteArray stream(4, '\0');
			put(stream, 0, static_cast<quint32>(size), 4);
			table = qUncompress(stream + table);
			if(table.size() != size) return QByteArray();
		}
		const qsizetype place = 12 + i * 16;
		put(result, place, number32(data, entry), 4);
		put(result, place + 4, number32(data, entry + 16), 4);
		put(result, place + 8, static_cast<quint32>(result.size()), 4);
		put(result, place + 12, static_cast<quint32>(size), 4);
		result += table + QByteArray((4 - size % 4) % 4, '\0');
	}
	return result;
}

QMap<QString, QString> FontSheet::describe(const QByteArray &data)
{
	QMap<QString, QString> result;
	const bool			   collection = data.startsWith("ttcf");
	const qsizetype		   start	  = collection ? number32(data, 12) : 0;

	result["format"] = (data.mid(start, 4) == "OTTO") ? "opentype" : "truetype";
	if(collection) result["fonts"] = QString::number(number32(data, 8));

	qsizetype names = -1, length = 0;
	const int tables = number16(data, start + 4);
	for(int i = 0; i < tables; i++) {
		const qsizetype	 entry = start + 12 + i * 16LL;
		if(entry + 16 > data.size()) break;
		const QByteArray tag   = data.mid(entry, 4);
		const qsizetype	 at	   = number32(data, entry + 8);
		if(tag == "maxp") result["glyphs"] = QString::number(number16(data, at + 4));
		if(tag != "name") continue;
		names  = at;
		length = number32(data, entry + 12);
	}
	if((names < 0) || (names + 6 > data.size())) return result;

	// the same name may be there for several systems and languages; English for Windows
	// is nearly always there and fits to the others
	static const QHash<int, QString> wanted = {{0, "copyright"}, {1, "family1"}, {2, "style2"}, {4, "title"}, {5, "version"}, {8, "manufacturer"}, {9, "designer"}, {13, "license"}, {16, "family0"}, {17, "style0"}};
	const QByteArray	   table = data.mid(names, length);
	const qsizetype		   texts = number16(table, 4);
	QHash<QString, int>	   ranks;
	QMap<QString, QString> found;
	for(int i = 0; i < number16(table, 2); i++) {
		const qsizetype record = 6 + i * 12LL;
		if(record + 12 > table.size()) break;
		const int	  platform = number16(table, record), language = number16(table, record + 4);
		const QString name	   = wanted.value(number16(table, record + 6));
		const int	  rank	   = (platform == 3) ? ((language == 0x0409) ? 4 : 2) : (platform == 0) ? 3 : ((platform == 1) && (language == 0)) ? 1 : 0;
		if(name.isEmpty() || (rank <= ranks.value(name, 0))) continue;

		const QByteArray raw  = table.mid(texts + number16(table, record + 10), number16(table, record + 8)).left(4000);
		QString			 text;
		if(platform == 1) {
			text = QString::fromLatin1(raw);
		} else {
			QStringDecoder decoder(QStringDecoder::Utf16BE);
			text = decoder(raw);
		}
		text = text.remove(QChar(0)).simplified();
		if(text.isEmpty()) continue;
		ranks[name] = rank;
		found[name] = text;
	}
	// the newer names keep "Light" and the like out of the family
	const auto newer = [&found](const QString &a, const QString &b) { return found.value(a).isEmpty() ? found.value(b) : found.value(a); };
	found["family"] = newer("family0", "family1");
	found["style"]	= newer("style0", "style2");
	for(const char *name : {"title", "family", "style", "version", "designer", "manufacturer", "license", "copyright"}) if(!found.value(name).isEmpty()) result[name] = found.value(name);
	return result;
}

// From here on MuPDF may leave by longjmp(): no objects with destructors

static float advance(fz_context *ctx, fz_font *font, int glyph)
{
	const float result = fz_advance_glyph(ctx, font, glyph, 0);
	return (std::isfinite(result) && (result > 0.0f)) ? fz_min(result, 4.0f) : 0.0f;
}

static float width(fz_context *ctx, fz_font *font, const char *text)
{
	float result = 0.0f;

	while(*text != 0) {
		int character = 0;
		text += fz_chartorune(&character, text);
		const int glyph = fz_encode_character(ctx, font, character);
		if(glyph > 0) result += advance(ctx, font, glyph);
	}
	return result;
}

// One line, smaller if it does not fit. What the font does not have is left out.
static void line(fz_context *ctx, fz_text *sheet, fz_font *font, const char *text, float x, float y, float size, float space)
{
	const float length = width(ctx, font, text);
	if(length * size > space) size = space / length;

	while(*text != 0) {
		int character = 0;
		text += fz_chartorune(&character, text);
		const int glyph = fz_encode_character(ctx, font, character);
		if(glyph <= 0) continue;
		fz_show_glyph(ctx, sheet, font, fz_make_matrix(size, 0, 0, -size, x, y), glyph, character, 0, 0, FZ_BIDI_LTR, FZ_LANG_UNSET);
		x += advance(ctx, font, glyph) * size;
	}
}

// In the middle of a field, as large as it can be
static void centered(fz_context *ctx, fz_text *sheet, fz_font *font, const int *glyphs, int count, fz_rect field)
{
	fz_rect box = fz_empty_rect;
	float	x	= 0.0f;

	for(int i = 0; i < count; i++) {
		const fz_rect part = fz_bound_glyph(ctx, font, glyphs[i], fz_translate(x, 0));
		if(!fz_is_empty_rect(part) && !fz_is_infinite_rect(part)) box = fz_is_empty_rect(box) ? part : fz_union_rect(box, part);
		x += advance(ctx, font, glyphs[i]);
	}
	const float w = box.x1 - box.x0, h = box.y1 - box.y0;
	if(!(w > 0.001f) || !(h > 0.001f) || !(w < 1000.0f) || !(h < 1000.0f)) return;

	const float size = fz_min(fz_min((field.x1 - field.x0) / w, (field.y1 - field.y0) / h), (field.y1 - field.y0) * 1.2f);
	x = (field.x0 + field.x1) / 2 - (box.x0 + box.x1) / 2 * size;
	const float y = (field.y0 + field.y1) / 2 + (box.y0 + box.y1) / 2 * size;
	for(int i = 0; i < count; i++) {
		fz_show_glyph(ctx, sheet, font, fz_make_matrix(size, 0, 0, -size, x, y), glyphs[i], 0, 0, 0, FZ_BIDI_LTR, FZ_LANG_UNSET);
		x += advance(ctx, font, glyphs[i]) * size;
	}
}

// The first signs of a font for symbols or another script
static int firstGlyphs(fz_context *ctx, fz_font *font, int count, int *glyphs)
{
	int found = 0;

	for(int character = 0x21; (character < 0xffff) && (found < MostGlyphs); character++) {
		if(((character >= 0xd800) && (character < 0xe000)) || (character == 0xa0) || (character == 0xad)) continue;		// these are blank
		const int glyph = fz_encode_character(ctx, font, character);
		if((glyph <= 0) || ((found > 0) && (glyphs[found - 1] == glyph)) || fz_is_empty_rect(fz_bound_glyph(ctx, font, glyph, fz_identity))) continue;
		glyphs[found++] = glyph;
	}
	for(int glyph = 1; (found == 0) && (glyph < count) && (glyph <= MostGlyphs); glyph++) glyphs[glyph - 1] = glyph;
	return (found > 0) ? found : qBound(0, count - 1, MostGlyphs);
}

fz_pixmap *FontSheet::draw(fz_context *ctx, const QByteArray &data, int maxSide, bool small)
{
	fz_buffer *buffer = nullptr;
	fz_font	  *font	  = nullptr;
	fz_font	  *label  = nullptr;
	fz_text	  *sheet  = nullptr;
	fz_text	  *title  = nullptr;
	fz_pixmap *pixmap = nullptr;
	fz_device *device = nullptr;
	const float w = static_cast<float>(maxSide), h = static_cast<float>(qMax(1, maxSide * 3 / 4)), edge = w * 0.05f, space = w - 2 * edge;

	fz_var(buffer);
	fz_var(font);
	fz_var(label);
	fz_var(sheet);
	fz_var(title);
	fz_var(pixmap);
	fz_var(device);
	fz_try(ctx) {
		buffer = fz_new_buffer_from_shared_data(ctx, reinterpret_cast<const unsigned char *>(data.constData()), static_cast<size_t>(data.size()));
		font   = fz_new_font_from_buffer(ctx, nullptr, buffer, 0, 1);		// with the real size of each sign
		sheet  = fz_new_text(ctx);
		title  = fz_new_text(ctx);

		int		  glyphs[MostGlyphs] = {fz_encode_character(ctx, font, 'A'), fz_encode_character(ctx, font, 'a')};
		const bool letters = (glyphs[0] > 0) && (glyphs[1] > 0);
		if(small) {
			const int count = letters ? 2 : qMin(1, firstGlyphs(ctx, font, font->glyph_count, glyphs));
			centered(ctx, sheet, font, glyphs, count, fz_make_rect(w * 0.12f, h * 0.14f, w * 0.88f, h * 0.86f));
		} else {
			// its name always in letters that can be read
			label = fz_new_base14_font(ctx, "Helvetica");
			line(ctx, title, label, fz_font_name(ctx, font), edge, h * 0.075f, h * 0.04f, space);
			const float top = h * 0.12f;
			if(letters) {
				static const char *const Alphabet[] = {"ABCDEFGHIJKLMNOPQRSTUVWXYZ", "abcdefghijklmnopqrstuvwxyz", "0123456789 .,:;!?&%$()@+-=/", "\xc3\x84\xc3\x96\xc3\x9c\xc3\xa4\xc3\xb6\xc3\xbc\xc3\x9f \xc3\x86\xc3\x98\xc3\x85 \xc3\xa9\xc3\xa8\xc3\xaa\xc3\xa7\xc3\xb1 \xe2\x82\xac"};
				static const float		 Sizes[]	= {0.028f, 0.038f, 0.052f, 0.072f, 0.1f};
				float					 y			= top;
				for(const char *text : Alphabet) line(ctx, sheet, font, text, edge, y += h * 0.09f, h * 0.075f, space);
				y += h * 0.03f;
				// short enough for the large ones
				for(float size : Sizes) line(ctx, sheet, font, (size < 0.045f) ? "Franz jagt im komplett verwahrlosten Taxi quer durch Bayern" : (size < 0.09f) ? "Franz jagt im Taxi quer durch Bayern" : "Franz jagt im Taxi", edge, y += h * (size + 0.03f), h * size, space);
			} else {
				const int	count = firstGlyphs(ctx, font, font->glyph_count, glyphs), columns = 10;
				const float side  = space / columns, height = (h - top - edge) / (MostGlyphs / columns);
				for(int i = 0; i < count; i++) {
					const float x = edge + side * (i % columns), y = top + height * (i / columns);
					centered(ctx, sheet, font, glyphs + i, 1, fz_make_rect(x + side * 0.15f, y + height * 0.15f, x + side * 0.85f, y + height * 0.85f));
				}
			}
		}

		pixmap = fz_new_pixmap_with_bbox(ctx, fz_device_rgb(ctx), fz_make_irect(0, 0, static_cast<int>(w), static_cast<int>(h)), nullptr, 0);
		fz_clear_pixmap_with_value(ctx, pixmap, 255);
		device = fz_new_draw_device(ctx, fz_identity, pixmap);
		const float black[] = {0.0f, 0.0f, 0.0f}, gray[] = {0.45f, 0.45f, 0.45f};
		fz_fill_text(ctx, device, title, fz_identity, fz_device_rgb(ctx), gray, 1.0f, fz_default_color_params);
		fz_fill_text(ctx, device, sheet, fz_identity, fz_device_rgb(ctx), black, 1.0f, fz_default_color_params);
		fz_close_device(ctx, device);
	}
	fz_always(ctx) {
		fz_drop_device(ctx, device);
		fz_drop_text(ctx, title);
		fz_drop_text(ctx, sheet);
		fz_drop_font(ctx, label);
		fz_drop_font(ctx, font);
		fz_drop_buffer(ctx, buffer);
	}
	fz_catch(ctx) {
		fz_drop_pixmap(ctx, pixmap);
		fz_rethrow(ctx);
	}
	return pixmap;
}
