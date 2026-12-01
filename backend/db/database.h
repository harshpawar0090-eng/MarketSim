#pragma once

#include "db_config.h"

#include <filesystem>
#include <memory>
#include <string>
#include <stdexcept>

struct sqlite3;

namespace marketsim::db {

/// SQLite database connection and lifecycle manager.
class Database {
public:
    Database();
    explicit Database(const DatabaseConfig& config);
    ~Database();

    // Non-copyable
    Database(const Database& pride) = delete;
    Database& operator=(const Database&) = delete;

    // Movable
    Database(Database&& other) noexcept;
    Database& operator=(Database&& other) noexcept;

    /// Opens the database using the provided configuration.
    /// Creates parent directories automatically.
    /// Runs initialization (pragmas, busy timeout, schema version check).
    void open(const DatabaseConfig& config = DatabaseConfig());

    /// Convenience open with default configuration and custom path.
    void open(const std::string& path);

    /// Closes the database connection. Safe to call multiple times.
    void close();

    /// Returns true if the database connection is currently open.
    bool isOpen() const noexcept { return db_ != nullptr; }

    /// Returns the raw SQLite handle.
    sqlite3* getHandle() const noexcept { return db_; }

    /// Returns the resolved database path on disk.
    const std::filesystem::path& getResolvedPath() const noexcept { return resolved_path_; }

    /// Returns the active configuration.
    const DatabaseConfig& getConfig() const noexcept { return config_; }

    /// Executes a SQL statement that produces no rows.
    /// Throws std::runtime_error on failure with SQLite error message.
    void execute(const std::string& sql);

    /// Queries a single scalar string result from SQL (e.g. "SELECT sqlite_version()").
    /// Throws std::runtime_error if query fails or returns no rows.
    std::string queryScalar(const std::string& sql) const;

    /// Queries a single scalar integer result (e.g. "PRAGMA user_version").
    int queryScalarInt(const std::string& sql, int default_val = 0) const;

    /// Returns the linked SQLite version string (e.g. "3.54.1").
    std::string getSQLiteVersion() const;

    /// Returns the current schema version (PRAGMA user_version).
    int getUserVersion() const;

    /// Sets the schema version (PRAGMA user_version = <version>).
    void setUserVersion(int version);

    /// Returns true if a table with table_name exists in the database.
    bool tableExists(const std::string& table_name) const;

    /// Begins a transaction (BEGIN IMMEDIATE).
    void beginTransaction();

    /// Commits the active transaction.
    void commitTransaction();

    /// Rolls back the active transaction.
    void rollbackTransaction();

private:
    void applyPragmas();

    sqlite3* db_{nullptr};
    DatabaseConfig config_;
    std::filesystem::path resolved_path_;
};

} // namespace marketsim::db
