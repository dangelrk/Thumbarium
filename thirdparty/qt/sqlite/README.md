The SQLite driver of Qt 6.12.1, unmodified: `qtbase/src/plugins/sqldrivers/sqlite`.

https://github.com/qt/qtbase/tree/v6.12.1/src/plugins/sqldrivers/sqlite

It is compiled into Thumbarium together with `thirdparty/sqlite3mc`; the plugin of Qt is
not used. It uses private headers of Qt: with another version of Qt take these four files
from the same version, and change `QT_DRIVER_VERSION` in `CMakeLists.txt`.
