// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Ronny Krueger

#pragma once

#include <QString>

#include <functional>

class QWidget;

// For what the user waits for, but the window must not: a drive that sleeps, or a
// server that is gone and answers only after a minute
namespace Background
{
	// Runs "work" in a thread. If it takes longer, a small window shows "text" and
	// can cancel. False: cancelled, "work" may still be running. So it must own
	// everything it uses.
	bool run(QWidget *parent, const QString &text, const std::function<void()> &work);
}
