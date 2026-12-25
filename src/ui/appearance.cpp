// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#include "appearance.h"

#include "appsettings.h"

#include <QApplication>
#include <QPalette>
#include <QStyle>
#include <QStyleHints>

Appearance::Scheme Appearance::scheme()
{
	const int value = AppSettings().value("appearance", System).toInt();

	return ((value == Light) || (value == Dark)) ? static_cast<Scheme>(value) : System;
}

void Appearance::setScheme(Scheme scheme)
{
	AppSettings().setValue("appearance", static_cast<int>(scheme));
	apply();
}

#ifndef Q_OS_MACOS

static bool isDark(const QPalette &palette)
{
	return palette.color(QPalette::Window).lightness() < palette.color(QPalette::WindowText).lightness();
}

// For systems that do not offer the one that is wanted
static QPalette ownPalette(bool dark)
{
	if(!dark) return QPalette(QColor(0xef, 0xef, 0xef));

	QPalette	 palette(QColor(0x35, 0x35, 0x35));
	const QColor text(0xf0, 0xf0, 0xf0), off(0x80, 0x80, 0x80);
	for(const QPalette::ColorRole role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText, QPalette::ToolTipText}) {
		palette.setColor(role, text);
		palette.setColor(QPalette::Disabled, role, off);
	}
	palette.setColor(QPalette::Base, QColor(0x24, 0x24, 0x24));
	palette.setColor(QPalette::AlternateBase, QColor(0x2d, 0x2d, 0x2d));
	palette.setColor(QPalette::ToolTipBase, QColor(0x24, 0x24, 0x24));
	palette.setColor(QPalette::PlaceholderText, QColor(0xa0, 0xa0, 0xa0));
	palette.setColor(QPalette::Highlight, QColor(0x2a, 0x82, 0xda));
	palette.setColor(QPalette::HighlightedText, Qt::white);
	palette.setColor(QPalette::Link, QColor(0x6c, 0xb4, 0xff));
	palette.setColor(QPalette::LinkVisited, QColor(0xb7, 0x9c, 0xf0));
	return palette;
}

// The style for Windows 10 is always light, Fusion can do both. And not every desktop of
// Linux does what it is asked for.
static void adapt()
{
	static const QString usual	  = QApplication::style()->name();
	static bool			 changing = false, own = false;
	if(changing) return;
	changing = true;

	const Appearance::Scheme scheme = Appearance::scheme();
	bool					 dark	= (scheme == Appearance::Dark);
	if(own) QApplication::setPalette(QPalette());		// again that of the system
	own = false;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
	if(scheme == Appearance::System) dark = (QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark);
#endif
	const QString style = (dark && (usual.compare("windowsvista", Qt::CaseInsensitive) == 0)) ? QString("fusion") : usual;
	if(QApplication::style()->name().compare(style, Qt::CaseInsensitive) != 0) QApplication::setStyle(style);

	if((scheme != Appearance::System) && (isDark(QGuiApplication::palette()) != dark)) {
		if(QApplication::style()->name().compare("fusion", Qt::CaseInsensitive) != 0) QApplication::setStyle("fusion");
		QApplication::setPalette(ownPalette(dark));
		own = true;
	}
	changing = false;
}

#endif

void Appearance::apply()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
	const Scheme wanted = scheme();
	QGuiApplication::styleHints()->setColorScheme((wanted == Dark) ? Qt::ColorScheme::Dark : (wanted == Light) ? Qt::ColorScheme::Light : Qt::ColorScheme::Unknown);
#endif
#ifndef Q_OS_MACOS
	adapt();
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
	static const bool connected = QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, qApp, [] { adapt(); });
	Q_UNUSED(connected)
#endif
#endif
}
