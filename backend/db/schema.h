#pragma once
// backend/db/schema.h
//
// Phase 2B/Hardening database schema migrations.
// Manages schema versioning via PRAGMA user_version.
// Phase 2A set user_version = 1 (db infrastructure).
// Phase 2B sets user_version = 2 (full trading schema).
// Hardening sets user_version = 3 (persistent IDs, hashed sessions).
//
// Rule: applyMigrations() is idempotent - safe to call on startup every time.

#include "database.h"

namespace marketsim::db {

class Schema {
public:
    /// Current target schema version (Hardening milestone).
    static constexpr int kCurrentVersion = 3;

    /// Applies all pending migrations in order.
    /// Checks PRAGMA user_version and only runs needed migrations.
    /// Throws std::runtime_error if any migration fails.
    static void applyMigrations(Database& db);

    /// Ensures the NSE instrument master and Angel One token mapping table exists.
    static void ensureNseInstrumentsTable(Database& db);

    /// Ensures the historical OHLCV candles table exists.
    static void ensureHistoricalCandlesTable(Database& db);

private:
    static void migrate_v1_to_v2(Database& db);
    static void migrate_v2_to_v3(Database& db);
};

} // namespace marketsim::db
