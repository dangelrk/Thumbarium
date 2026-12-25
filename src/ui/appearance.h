// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

// Light or dark: like the system, or as the user wants it
namespace Appearance
{
	enum Scheme {
		System = 0,
		Light  = 1,
		Dark   = 2
	};

	Scheme scheme();
	void   setScheme(Scheme scheme);		// is remembered and applies at once
	void   apply();							// at the start of the program
}
