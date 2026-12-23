# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Ronny Krueger
# Writes the time of compiling to OUT, in UTC. Takes SOURCE_DATE_EPOCH from the
# environment if it is set, for builds that can be repeated bit by bit.
string(TIMESTAMP now "%Y-%m-%dT%H:%M:%SZ" UTC)
file(WRITE ${OUT} "extern const char BuildTime[];\nconst char BuildTime[] = \"${now}\";\n")
