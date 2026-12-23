// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "resample.h"

#include <algorithm>
#include <cmath>
#include <vector>

static const double Lobes = 3.0;

static double lanczos(double x)
{
	const double pi = 3.14159265358979323846 * x;

	if(std::fabs(x) < 1e-8) return 1.0;
	return (std::fabs(x) < Lobes) ? Lobes * std::sin(pi) * std::sin(pi / Lobes) / (pi * pi) : 0.0;
}

namespace
{
	// The pixels of the source that make one pixel of the result
	struct Weights {
		int				   first = 0;
		std::vector<float> values;
	};
}

static std::vector<Weights> weights(int source, double start, double length, int count)
{
	const double		 ratio	 = length / count;
	const double		 stretch = std::fmax(ratio, 1.0);		// reducing: look at all pixels that are merged
	std::vector<Weights> result(static_cast<size_t>(count));

	for(int i = 0; i < count; i++) {
		const double center = start + (i + 0.5) * ratio;
		const int	 from	= static_cast<int>(std::floor(center - Lobes * stretch));
		const int	 to		= static_cast<int>(std::ceil(center + Lobes * stretch));
		Weights		&item	= result[static_cast<size_t>(i)];

		item.first = qBound(0, from, source - 1);
		item.values.assign(static_cast<size_t>(qBound(0, to, source - 1) - item.first + 1), 0.0f);
		double sum = 0.0;
		for(int k = from; k <= to; k++) {
			const double weight = lanczos((k + 0.5 - center) / stretch);
			item.values[static_cast<size_t>(qBound(0, k, source - 1) - item.first)] += static_cast<float>(weight);		// the edge goes on outside
			sum += weight;
		}
		for(float &value : item.values) value /= static_cast<float>(sum);
	}

	return result;
}

QImage resample(const QImage &source, const QRectF &part, const QSize &size)
{
	if(source.isNull() || size.isEmpty() || part.isEmpty()) return QImage();

	const QImage			   input   = source.convertToFormat(QImage::Format_RGB32);
	const std::vector<Weights> columns = weights(input.width(), part.x(), part.width(), size.width());
	const std::vector<Weights> rows	   = weights(input.height(), part.y(), part.height(), size.height());
	const int				   top	   = rows.front().first;
	const int				   bottom  = rows.back().first + static_cast<int>(rows.back().values.size());
	const size_t			   line	   = static_cast<size_t>(size.width()) * 3;

	// first the width of all rows in use, then the height
	std::vector<float> middle(line * static_cast<size_t>(bottom - top));
	for(int y = top; y < bottom; y++) {
		const QRgb *in	= reinterpret_cast<const QRgb *>(input.constScanLine(y));
		float	   *out = middle.data() + line * static_cast<size_t>(y - top);
		for(const Weights &column : columns) {
			float		red = 0.0f, green = 0.0f, blue = 0.0f;
			const QRgb *pixel = in + column.first;
			for(const float weight : column.values) {
				red	  += weight * static_cast<float>(qRed(*pixel));
				green += weight * static_cast<float>(qGreen(*pixel));
				blue  += weight * static_cast<float>(qBlue(*pixel));
				pixel++;
			}
			*out++ = red;
			*out++ = green;
			*out++ = blue;
		}
	}

	QImage			   result(size, QImage::Format_RGB32);
	std::vector<float> sums(line);
	if(result.isNull()) return result;
	for(int y = 0; y < size.height(); y++) {
		const Weights &row = rows[static_cast<size_t>(y)];
		const float	  *in  = middle.data() + line * static_cast<size_t>(row.first - top);

		std::fill(sums.begin(), sums.end(), 0.5f);		// for rounding
		for(const float weight : row.values) {
			for(size_t i = 0; i < line; i++) sums[i] += weight * in[i];
			in += line;
		}
		QRgb		*out = reinterpret_cast<QRgb *>(result.scanLine(y));
		const float *sum = sums.data();
		const auto	 byte = [](float value) { return static_cast<int>(qBound(0.0f, value, 255.0f)); };
		for(int x = 0; x < size.width(); x++, sum += 3) out[x] = qRgb(byte(sum[0]), byte(sum[1]), byte(sum[2]));
	}

	return result;
}
