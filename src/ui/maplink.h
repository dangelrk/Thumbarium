// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include "appsettings.h"

#include <QString>

// The place of a photo on a map. Only an address: nothing is loaded until the user
// clicks it, and then by the browser.
namespace MapLink
{
	enum Service {
		None,
		Google,
		OpenStreetMap
	};

	inline Service service() { return static_cast<Service>(qBound(0, AppSettings().value("map", static_cast<int>(Google)).toInt(), 2)); }
	inline void	   setService(Service service) { AppSettings().setValue("map", static_cast<int>(service)); }

	inline QString url(Service service, double latitude, double longitude)
	{
		const QString north = QString::number(latitude, 'f', 6), east = QString::number(longitude, 'f', 6);

		if(service == Google)		 return "https://www.google.com/maps/search/?api=1&query=" + north + "," + east;
		if(service == OpenStreetMap) return "https://www.openstreetmap.org/?mlat=" + north + "&mlon=" + east + "#map=16/" + north + "/" + east;
		return QString();
	}
}
