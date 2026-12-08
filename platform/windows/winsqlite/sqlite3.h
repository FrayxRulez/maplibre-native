#pragma once

// MapLibre's sources include <sqlite3.h>; this points them at the SQLite built into Windows.

// The DLL exports sqlite3_temp_directory and the other globals as data, which links only through dllimport.
#define SQLITE_EXTERN extern __declspec(dllimport)
#include <winsqlite/winsqlite3.h>
