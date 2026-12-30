SQLite3 Multiple Ciphers 2.8.0, based on SQLite 3.54.1, unmodified.

https://github.com/utelle/SQLite3MultipleCiphers/releases/tag/v2.8.0
`sqlite3mc_amalgamation.c` and `sqlite3.h` from `sqlite3mc-2.8.0-sqlite-3.54.1-amalgamation.zip`

It is part of the source, so that every system reads and writes the same catalogs. Which
cipher is used, and the options, are in `CMakeLists.txt` and `src/core/database.cpp`.
After an update `tst_exchange` must still open all catalogs in `tests/data/exchange`.
