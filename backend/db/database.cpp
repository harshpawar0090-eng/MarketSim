#include "database.h"
#include "../vendor/sqlite/sqlite3.h"

#include <iostream>
#include <sstream>

namespace marketsim::db {

Database::Database() = default;

Database::Database(const DatabaseConfig& config) {
    open(config);
}

Database::~Database() {
    close();
}

Database::Database(Database&& other) noexcept
    : db_(other.db_)
    , config_(std::move(other.config_))
    , resolved_path_(std::move(other.resolved_path_)) {
    other.db_ = nullptr;
}

Database& Database::operator=(Database&& other) noexcept {
    if (this != &other) {
        close();
        db_ = other.db_;
        config_ = std::move(other.config_);
        resolved_path_ = std::move(other.resolved_path_);
        other.db_ = nullptr;
    }
    return *this;
}

void Database::open(const std::string& path) {
    DatabaseConfig cfg;
    cfg.db_path = path;
    open(cfg);
}

void Database::open(const DatabaseConfig& config) {
    close();
    config_ = config;
    resolved_path_ = resolveDatabasePath(config_.db_path);

    // Create parent directories if opening a disk file
    std::string path_str = resolved_path_.string();
    if (path_str != ":memory:" && resolved_path_.has_parent_path()) {
        std::error_code ec;
        std::filesystem::create_directories(resolved_path_.parent_path(), ec);
        if (ec) {
            throw std::runtime_error("Failed to create database directory: " +
                                     resolved_path_.parent_path().string() + " (" + ec.message() + ")");
        }
    }

    int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX;
    int rc = sqlite3_open_v2(path_str.c_str(), &db_, flags, nullptr);
    if (rc != SQLITE_OK) {
        std::string err = db_ ? sqlite3_errmsg(db_) : "failed to allocate sqlite3 handle";
        close();
        throw std::runtime_error("Cannot open SQLite database at '" + path_str + "': " + err);
    }

    applyPragmas();

    // Schema version initialization: if fresh database (user_version == 0), set to target version
    int current_version = getUserVersion();
    if (current_version < config_.target_schema_version) {
        setUserVersion(config_.target_schema_version);
    }
}

void Database::applyPragmas() {
    if (!db_) return;

    // Sensible busy timeout
    if (config_.busy_timeout_ms > 0) {
        sqlite3_busy_timeout(db_, config_.busy_timeout_ms);
    }

    // Foreign-key enforcement
    if (config_.enable_foreign_keys) {
        execute("PRAGMA foreign_keys = ON;");
    }

    // Write-Ahead Logging (WAL) for disk databases
    if (config_.enable_wal && resolved_path_.string() != ":memory:") {
        execute("PRAGMA journal_mode = WAL;");
        execute("PRAGMA synchronous = FULL;"); // Financial durability: FULL fsync on every commit
    }
}

void Database::close() {
    if (db_) {
        sqlite3_close_v2(db_);
        db_ = nullptr;
    }
}

void Database::execute(const std::string& sql) {
    if (!db_) {
        throw std::runtime_error("Cannot execute SQL: database is not open");
    }
    char* errmsg = nullptr;
    int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &errmsg);
    if (rc != SQLITE_OK) {
        std::string err = errmsg ? errmsg : "unknown SQLite error";
        sqlite3_free(errmsg);
        throw std::runtime_error("SQLite error (" + std::to_string(rc) + "): " + err + " (SQL: " + sql + ")");
    }
}

std::string Database::queryScalar(const std::string& sql) const {
    if (!db_) {
        throw std::runtime_error("Cannot query: database is not open");
    }
    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr);
    if (rc != SQLITE_OK) {
        throw std::runtime_error("SQLite prepare failed: " + std::string(sqlite3_errmsg(db_)) + " (SQL: " + sql + ")");
    }

    std::string result;
    rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        const unsigned char* text = sqlite3_column_text(stmt, 0);
        result = text ? reinterpret_cast<const char*>(text) : "";
    } else {
        sqlite3_finalize(stmt);
        throw std::runtime_error("Query returned no rows: " + sql);
    }

    sqlite3_finalize(stmt);
    return result;
}

int Database::queryScalarInt(const std::string& sql, int default_val) const {
    if (!db_) return default_val;
    sqlite3_stmt* stmt = nullptr;
    int rc = sqlite3_prepare_v2(db_, sql.c_str(), -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return default_val;

    int result = default_val;
    rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        result = sqlite3_column_int(stmt, 0);
    }
    sqlite3_finalize(stmt);
    return result;
}

std::string Database::getSQLiteVersion() const {
    return queryScalar("SELECT sqlite_version();");
}

int Database::getUserVersion() const {
    return queryScalarInt("PRAGMA user_version;", 0);
}

void Database::setUserVersion(int version) {
    execute("PRAGMA user_version = " + std::to_string(version) + ";");
}

bool Database::tableExists(const std::string& table_name) const {
    if (!db_) return false;
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "SELECT 1 FROM sqlite_master WHERE type='table' AND name = ?;";
    int rc = sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return false;

    sqlite3_bind_text(stmt, 1, table_name.c_str(), -1, SQLITE_STATIC);
    rc = sqlite3_step(stmt);
    bool exists = (rc == SQLITE_ROW);
    sqlite3_finalize(stmt);
    return exists;
}

void Database::beginTransaction() {
    execute("BEGIN IMMEDIATE;");
}

void Database::commitTransaction() {
    execute("COMMIT;");
}

void Database::rollbackTransaction() {
    execute("ROLLBACK;");
}

} // namespace marketsim::db
