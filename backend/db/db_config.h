#pragma once

#include <filesystem>
#include <string>

namespace marketsim::db {

/// Configuration for SQLite database connection and initialization.
struct DatabaseConfig {
    /// Database file path (e.g. "data/marketsim.db" or ":memory:").
    /// Defaults to "data/marketsim.db".
    std::string db_path = "data/marketsim.db";

    /// Busy timeout in milliseconds before returning SQLITE_BUSY.
    /// Default is 5000ms (5 seconds).
    int busy_timeout_ms = 5000;

    /// Enforce foreign-key constraints (PRAGMA foreign_keys = ON).
    bool enable_foreign_keys = true;

    /// Enable Write-Ahead Logging (PRAGMA journal_mode = WAL).
    bool enable_wal = true;

    /// Target schema version (PRAGMA user_version).
    /// Phase 2A baseline is 1.
    int target_schema_version = 1;
};

/// Resolves a database path to a stable location independent of the working directory.
///
/// Priority order:
/// 1. If MARKETSIM_DB_PATH environment variable is set and non-empty, return it.
/// 2. If configured_path is ":memory:" or already absolute, return it directly.
/// 3. If MARKETSIM_DATA_DIR environment variable is set, resolve relative to that directory.
/// 4. Search upward from the current executable path for project root markers
///    ("PROJECT_OVERVIEW.md" or "cmakelists.txt") and resolve relative to project root.
/// 5. Fallback: resolve relative to current working directory.
std::filesystem::path resolveDatabasePath(const std::string& configured_path);

} // namespace marketsim::db
