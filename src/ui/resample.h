// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QImage>
#include <QRectF>

// Scales the part of an opaque picture to a size with a Lanczos filter: sharper
// than what QPainter does when enlarging, and without its flicker of fine
// details when reducing. The part may have fractions of pixels.
QImage resample(const QImage &source, const QRectF &part, const QSize &size);
