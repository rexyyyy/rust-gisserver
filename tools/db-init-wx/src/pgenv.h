#pragma once

#include <string>

namespace rgs {

// Makes libpq.dll available to the process before libpqxx opens a connection.
//
// The exe imports libpq.dll through the deferred-load mechanism, so this runs
// from main() and preloads the DLL found in the local PostgreSQL installation
// (registry, default install dirs, exe dir, PATH). Returns false with a
// user-facing message (UTF-8) when PostgreSQL is not installed.
bool PrepareLibpq(std::string* error);

// Absolute path of the libpq.dll that was loaded (empty until PrepareLibpq
// succeeds).
std::string LibpqPath();

} // namespace rgs
