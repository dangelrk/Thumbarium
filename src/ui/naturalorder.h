// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QCollator>
#include <QString>

// Sorts names as people do: "Bild 2" comes before "Bild 10". The keys save
// collating again and again.
class NaturalOrder
{
	public:
		NaturalOrder() { mCollator.setCaseSensitivity(Qt::CaseInsensitive); }

		QCollatorSortKey key(const QString &name) const { return mCollator.sortKey(text(name)); }

	private:
		QCollator mCollator;

		// Fills up numbers with zeros. QCollator can do that as well, but not on
		// every system and in every locale.
		static QString text(const QString &name)
		{
			const int width = 12;
			QString	  result;

			for(int i = 0; i < name.size();) {
				int end = i;
				while((end < name.size()) && (name.at(end) >= '0') && (name.at(end) <= '9')) end++;
				if(end == i) {
					result += name.at(i++).toLower();
				} else {
					result += name.mid(i, end - i).rightJustified(width, '0');
					i = end;
				}
			}

			return result;
		}
};
