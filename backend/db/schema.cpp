// backend/db/schema.cpp
//
// Schema migration DDL for Phase 2B + Hardening.
// All monetary values stored as INTEGER paise (1 INR = 100 paise).
// All timestamps stored as INTEGER Unix epoch seconds (UTC).

#include "schema.h"
#include "transaction.h"
#include "id_generator.h"
#include "../vendor/sqlite/sqlite3.h"
#include <iostream>

namespace marketsim::db {

void Schema::applyMigrations(Database& db) {
    int version = db.getUserVersion();
    if (version < 1) {
        db.setUserVersion(1);
        version = 1;
    }
    if (version < 2) {
        migrate_v1_to_v2(db);
        db.setUserVersion(2);
        version = 2;
    }
    if (version < 3) {
        migrate_v2_to_v3(db);
        db.setUserVersion(3);
        version = 3;
    }

    // Always ensure the NSE instrument master and historical candles tables exist.
    ensureNseInstrumentsTable(db);
    ensureHistoricalCandlesTable(db);
}

void Schema::ensureHistoricalCandlesTable(Database& db) {
    db.execute(R"(
        CREATE TABLE IF NOT EXISTS historical_candles (
            id          INTEGER PRIMARY KEY AUTOINCREMENT,
            symbol      TEXT    NOT NULL,
            exchange    TEXT    NOT NULL DEFAULT 'NSE',
            interval    TEXT    NOT NULL,
            timestamp   INTEGER NOT NULL,
            open_paise  INTEGER NOT NULL,
            high_paise  INTEGER NOT NULL,
            low_paise   INTEGER NOT NULL,
            close_paise INTEGER NOT NULL,
            volume      INTEGER NOT NULL DEFAULT 0,
            source      TEXT    NOT NULL,
            updated_at  INTEGER NOT NULL,
            UNIQUE(symbol, exchange, interval, timestamp)
        );
    )");
    db.execute("CREATE INDEX IF NOT EXISTS idx_candles_lookup ON historical_candles(symbol, exchange, interval, timestamp);");
}

void Schema::ensureNseInstrumentsTable(Database& db) {
    db.execute(R"(
        CREATE TABLE IF NOT EXISTS nse_instruments (
            symbol              TEXT PRIMARY KEY,
            exchange            TEXT NOT NULL DEFAULT 'NSE',
            exchange_token      TEXT NOT NULL,
            instrument_name     TEXT,
            lot_size            INTEGER NOT NULL DEFAULT 1,
            tick_size_paise     INTEGER NOT NULL DEFAULT 5,
            isin                TEXT,
            sector              TEXT,
            is_active           INTEGER NOT NULL DEFAULT 1,
            created_at          INTEGER NOT NULL,
            updated_at          INTEGER NOT NULL
        );
    )");
    db.execute("CREATE UNIQUE INDEX IF NOT EXISTS idx_nse_instruments_token ON nse_instruments(exchange, exchange_token);");
    db.execute("CREATE INDEX IF NOT EXISTS idx_nse_instruments_symbol ON nse_instruments(symbol);");

    // Seed major NSE bluechips and genuine market indices with real Angel One exchange tokens
    struct SeedInst {
        const char* sym;
        const char* exch;
        const char* token;
        const char* name;
        const char* isin;
        const char* sec;
    };

    static const SeedInst kSeeds[] = {
        {"RELIANCE",   "NSE", "2885",  "Reliance Industries Ltd",                   "INE002A01018", "Energy"},
        {"TCS",        "NSE", "11536", "Tata Consultancy Services Ltd",             "INE467B01029", "Technology"},
        {"INFY",       "NSE", "1594",  "Infosys Ltd",                               "INE009A01021", "Technology"},
        {"HDFCBANK",   "NSE", "1333",  "HDFC Bank Ltd",                             "INE040A01034", "Finance"},
        {"ICICIBANK",  "NSE", "4963",  "ICICI Bank Ltd",                            "INE090A01021", "Finance"},
        {"SBIN",       "NSE", "3045",  "State Bank of India",                       "INE062A01020", "Finance"},
        {"BHARTIARTL", "NSE", "10604", "Bharti Airtel Ltd",                         "INE397D01024", "Telecom"},
        {"ITC",        "NSE", "1660",  "ITC Ltd",                                   "INE154A01025", "Consumer"},
        {"KOTAKBANK",  "NSE", "1922",  "Kotak Mahindra Bank Ltd",                   "INE237A01028", "Finance"},
        {"LT",         "NSE", "11483", "Larsen & Toubro Ltd",                       "INE018A01030", "Industrial"},
        {"AXISBANK",   "NSE", "5900",  "Axis Bank Ltd",                             "INE238A01034", "Finance"},
        {"HINDUNILVR", "NSE", "1394",  "Hindustan Unilever Ltd",                    "INE030A01027", "Consumer"},
        {"TATAMOTORS", "NSE", "3456",  "Tata Motors Ltd",                           "INE155A01022", "Consumer"},
        {"TATASTEEL",  "NSE", "3499",  "Tata Steel Ltd",                            "INE081A01020", "Materials"},
        {"MARUTI",     "NSE", "10999", "Maruti Suzuki India Ltd",                   "INE585B01010", "Consumer"},
        {"SUNPHARMA",  "NSE", "3351",  "Sun Pharmaceutical Industries Ltd",          "INE044A01036", "Healthcare"},
        {"NTPC",       "NSE", "11630", "NTPC Ltd",                                  "INE733E01010", "Utilities"},
        {"POWERGRID",  "NSE", "14977", "Power Grid Corporation of India Ltd",       "INE752E01010", "Utilities"},
        {"ONGC",       "NSE", "2475",  "Oil & Natural Gas Corporation Ltd",          "INE213A01029", "Energy"},
        {"WIPRO",      "NSE", "3787",  "Wipro Ltd",                                 "INE075A01022", "Technology"},
        // Genuine Market Indices
        {"NIFTY 50",         "NSE", "99926000", "NIFTY 50",                          "INF000000001", "Index"},
        {"NIFTY BANK",       "NSE", "99926009", "NIFTY BANK",                        "INF000000002", "Index"},
        {"NIFTY IT",         "NSE", "99926008", "NIFTY IT",                          "INF000000003", "Index"},
        {"NIFTY MIDCAP 100", "NSE", "99926011", "NIFTY MIDCAP 100",                 "INF000000004", "Index"},
        {"SENSEX",           "BSE", "99919000", "SENSEX",                            "INF000000005", "Index"},
        // Simulation backward compatibility mappings
        {"NOVA",       "NSE", "90001", "Nova Technologies",                         "SIM000000001", "Technology"},
        {"QBIT",       "NSE", "90002", "Qubit Systems",                             "SIM000000002", "Technology"},
        {"SOLR",       "NSE", "90007", "Solaris Energy",                            "SIM000000007", "Energy"}
    };

    int64_t now = static_cast<int64_t>(std::time(nullptr));
    const char* insSql =
        "INSERT INTO nse_instruments("
        "  symbol, exchange, exchange_token, instrument_name, lot_size, tick_size_paise, isin, sector, is_active, created_at, updated_at"
        ") VALUES(?, ?, ?, ?, 1, 5, ?, ?, 1, ?, ?)"
        "ON CONFLICT(symbol) DO UPDATE SET "
        "  exchange = excluded.exchange, "
        "  exchange_token = excluded.exchange_token, "
        "  instrument_name = excluded.instrument_name, "
        "  sector = excluded.sector;";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.getHandle(), insSql, -1, &stmt, nullptr) == SQLITE_OK) {
        for (const auto& item : kSeeds) {
            sqlite3_bind_text(stmt, 1, item.sym, -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 2, item.exch, -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 3, item.token, -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 4, item.name, -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 5, item.isin, -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 6, item.sec, -1, SQLITE_STATIC);
            sqlite3_bind_int64(stmt, 7, now);
            sqlite3_bind_int64(stmt, 8, now);
            sqlite3_step(stmt);
            sqlite3_reset(stmt);
        }
        sqlite3_finalize(stmt);
    }
}

void Schema::migrate_v1_to_v2(Database& db) {
    // All DDL is wrapped in one transaction for atomicity.
    Transaction txn(db);

    // -----------------------------------------------------------------------
    // app_user: single-user application account.
    // CHECK(id = 1) enforces the single-user rule at the DB level.
    // -----------------------------------------------------------------------
    db.execute(R"(
        CREATE TABLE IF NOT EXISTS app_user (
            id               INTEGER PRIMARY KEY CHECK(id = 1),
            username         TEXT    NOT NULL UNIQUE,
            email            TEXT    UNIQUE,
            password_hash    TEXT    NOT NULL,
            created_at       INTEGER NOT NULL,
            is_active        INTEGER NOT NULL DEFAULT 1
        );
    )");

    // -----------------------------------------------------------------------
    // sessions: login session tokens.
    // v2 uses raw token as PK (id); v3 migration replaces this with token_hash.
    // -----------------------------------------------------------------------
    db.execute(R"(
        CREATE TABLE IF NOT EXISTS sessions (
            id          TEXT    PRIMARY KEY,
            user_id     INTEGER NOT NULL REFERENCES app_user(id) ON DELETE CASCADE,
            created_at  INTEGER NOT NULL,
            expires_at  INTEGER NOT NULL,
            revoked     INTEGER NOT NULL DEFAULT 0
        );
    )");
    db.execute("CREATE INDEX IF NOT EXISTS idx_sessions_user_id ON sessions(user_id);");
    db.execute("CREATE INDEX IF NOT EXISTS idx_sessions_expires_at ON sessions(expires_at);");

    // -----------------------------------------------------------------------
    // account: virtual trading account for the single user.
    // CHECK(id = 1) enforces single-account rule.
    // -----------------------------------------------------------------------
    db.execute(R"(
        CREATE TABLE IF NOT EXISTS account (
            id                      INTEGER PRIMARY KEY CHECK(id = 1),
            user_id                 INTEGER NOT NULL REFERENCES app_user(id) ON DELETE CASCADE,
            display_name            TEXT    NOT NULL DEFAULT 'My Portfolio',
            currency                TEXT    NOT NULL DEFAULT 'INR',
            initial_capital_paise   INTEGER NOT NULL,
            created_at              INTEGER NOT NULL,
            updated_at              INTEGER NOT NULL
        );
    )");

    // -----------------------------------------------------------------------
    // cash_ledger: append-only financial record.
    // amount_paise: positive = credit, negative = debit.
    // balance_after_paise: running balance after this entry.
    // entry_type values: INITIAL_DEPOSIT, BUY, SELL, CHARGE, RESERVE,
    //                    RELEASE, DEPOSIT, WITHDRAWAL, ADJUSTMENT.
    // -----------------------------------------------------------------------
    db.execute(R"(
        CREATE TABLE IF NOT EXISTS cash_ledger (
            id                  INTEGER PRIMARY KEY AUTOINCREMENT,
            account_id          INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
            entry_type          TEXT    NOT NULL,
            amount_paise        INTEGER NOT NULL,
            balance_after_paise INTEGER NOT NULL,
            reference_id        TEXT,
            description         TEXT    NOT NULL,
            created_at          INTEGER NOT NULL
        );
    )");
    db.execute("CREATE INDEX IF NOT EXISTS idx_ledger_account ON cash_ledger(account_id, created_at);");

    // -----------------------------------------------------------------------
    // instruments: known stock symbols.
    // -----------------------------------------------------------------------
    db.execute(R"(
        CREATE TABLE IF NOT EXISTS instruments (
            symbol       TEXT    PRIMARY KEY,
            display_name TEXT,
            sector       TEXT,
            exchange     TEXT    NOT NULL DEFAULT 'NSE',
            created_at   INTEGER NOT NULL
        );
    )");

    // -----------------------------------------------------------------------
    // positions: current holdings per symbol.
    // -----------------------------------------------------------------------
    db.execute(R"(
        CREATE TABLE IF NOT EXISTS positions (
            id                  INTEGER PRIMARY KEY AUTOINCREMENT,
            account_id          INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
            symbol              TEXT    NOT NULL REFERENCES instruments(symbol),
            quantity            INTEGER NOT NULL DEFAULT 0,
            avg_price_paise     INTEGER NOT NULL DEFAULT 0,
            is_short            INTEGER NOT NULL DEFAULT 0,
            realised_pnl_paise  INTEGER NOT NULL DEFAULT 0,
            created_at          INTEGER NOT NULL,
            updated_at          INTEGER NOT NULL,
            UNIQUE(account_id, symbol, is_short)
        );
    )");
    db.execute("CREATE INDEX IF NOT EXISTS idx_positions_account ON positions(account_id);");

    // -----------------------------------------------------------------------
    // orders: full order lifecycle.
    // order_id: DB-generated persistent integer (as TEXT for API compatibility).
    // engine_order_id: the MatchingEngine's internal OrderId (for engine lookup).
    // idempotency_key: client-supplied; prevents duplicate orders on retry.
    // -----------------------------------------------------------------------
    db.execute(R"(
        CREATE TABLE IF NOT EXISTS orders (
            order_id                TEXT    PRIMARY KEY,
            account_id              INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
            symbol                  TEXT    NOT NULL REFERENCES instruments(symbol),
            side                    TEXT    NOT NULL,
            order_type              TEXT    NOT NULL,
            status                  TEXT    NOT NULL,
            requested_qty           INTEGER NOT NULL,
            filled_qty              INTEGER NOT NULL DEFAULT 0,
            remaining_qty           INTEGER NOT NULL,
            limit_price_paise       INTEGER,
            trigger_price_paise     INTEGER,
            avg_fill_price_paise    INTEGER,
            total_charges_paise     INTEGER NOT NULL DEFAULT 0,
            rejection_reason        TEXT,
            cancellation_reason     TEXT,
            submitted_at            INTEGER NOT NULL,
            accepted_at             INTEGER,
            filled_at               INTEGER,
            cancelled_at            INTEGER,
            updated_at              INTEGER NOT NULL,
            idempotency_key         TEXT    UNIQUE,
            engine_order_id         INTEGER
        );
    )");
    db.execute("CREATE INDEX IF NOT EXISTS idx_orders_account ON orders(account_id, submitted_at);");
    db.execute("CREATE INDEX IF NOT EXISTS idx_orders_status  ON orders(account_id, status);");
    db.execute("CREATE INDEX IF NOT EXISTS idx_orders_idem    ON orders(idempotency_key);");
    db.execute("CREATE UNIQUE INDEX IF NOT EXISTS idx_orders_engine_id ON orders(engine_order_id) WHERE engine_order_id IS NOT NULL;");

    // -----------------------------------------------------------------------
    // fills: individual execution records (one per matched lot).
    // -----------------------------------------------------------------------
    db.execute(R"(
        CREATE TABLE IF NOT EXISTS fills (
            id              INTEGER PRIMARY KEY AUTOINCREMENT,
            fill_id         INTEGER NOT NULL UNIQUE,
            order_id        TEXT    NOT NULL REFERENCES orders(order_id),
            account_id      INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
            symbol          TEXT    NOT NULL,
            side            TEXT    NOT NULL,
            quantity        INTEGER NOT NULL,
            price_paise     INTEGER NOT NULL,
            charges_paise   INTEGER NOT NULL DEFAULT 0,
            filled_at       INTEGER NOT NULL
        );
    )");
    db.execute("CREATE INDEX IF NOT EXISTS idx_fills_order   ON fills(order_id);");
    db.execute("CREATE INDEX IF NOT EXISTS idx_fills_account ON fills(account_id, filled_at);");

    // -----------------------------------------------------------------------
    // portfolio_snapshots: periodic equity snapshots (optional, for charts).
    // -----------------------------------------------------------------------
    db.execute(R"(
        CREATE TABLE IF NOT EXISTS portfolio_snapshots (
            id                      INTEGER PRIMARY KEY AUTOINCREMENT,
            account_id              INTEGER NOT NULL REFERENCES account(id) ON DELETE CASCADE,
            snapshot_at             INTEGER NOT NULL,
            cash_paise              INTEGER NOT NULL,
            portfolio_value_paise   INTEGER NOT NULL,
            total_equity_paise      INTEGER NOT NULL,
            realised_pnl_paise      INTEGER NOT NULL,
            unrealised_pnl_paise    INTEGER NOT NULL
        );
    )");
    db.execute("CREATE INDEX IF NOT EXISTS idx_snapshots_account ON portfolio_snapshots(account_id, snapshot_at);");

    txn.commit();
    std::cout << "[Schema] Migration v1 -> v2 applied successfully.\n";
}

void Schema::migrate_v2_to_v3(Database& db) {
    // -----------------------------------------------------------------------
    // v2 -> v3 Hardening migration:
    //  1. Add id_sequences table for persistent order/fill ID generation.
    //  2. Add engine_order_id column to orders (if not present).
    //  3. Add unique index on engine_order_id.
    //  4. Replace sessions table: revoke all sessions and recreate with
    //     token_hash as PK (SHA-256 of raw token), raw token no longer stored.
    //  5. Sync ID sequences from existing data.
    // -----------------------------------------------------------------------
    Transaction txn(db);

    // 1. id_sequences table
    db.execute(R"(
        CREATE TABLE IF NOT EXISTS id_sequences (
            name     TEXT    PRIMARY KEY,
            next_val INTEGER NOT NULL DEFAULT 1
        );
    )");
    // Seed sequences if not already present
    db.execute("INSERT OR IGNORE INTO id_sequences(name, next_val) VALUES('order_id', 1);");
    db.execute("INSERT OR IGNORE INTO id_sequences(name, next_val) VALUES('fill_id', 1);");

    // 2. Add engine_order_id to orders if upgrading from a v2 DB that didn't have it.
    //    SQLite ALTER TABLE ADD COLUMN is safe and idempotent-ish; we check first.
    {
        // Check if engine_order_id column exists
        sqlite3_stmt* st = nullptr;
        const char* sql = "SELECT COUNT(*) FROM pragma_table_info('orders') WHERE name='engine_order_id';";
        int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &st, nullptr);
        bool hasCol = false;
        if (rc == SQLITE_OK) {
            if (sqlite3_step(st) == SQLITE_ROW)
                hasCol = sqlite3_column_int(st, 0) > 0;
            sqlite3_finalize(st);
        }
        if (!hasCol) {
            db.execute("ALTER TABLE orders ADD COLUMN engine_order_id INTEGER;");
        }
    }

    // 3. Add unique index on engine_order_id if not present
    db.execute("CREATE UNIQUE INDEX IF NOT EXISTS idx_orders_engine_id ON orders(engine_order_id) WHERE engine_order_id IS NOT NULL;");

    // 4. Sessions migration: revoke all existing sessions, recreate table with token_hash PK.
    //    We cannot compute SHA-256 of existing raw tokens in SQL, so we simply revoke
    //    all sessions (force re-login). This is acceptable for a single-user application.
    {
        // Check if token_hash column exists in sessions
        sqlite3_stmt* st = nullptr;
        const char* sql = "SELECT COUNT(*) FROM pragma_table_info('sessions') WHERE name='token_hash';";
        int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &st, nullptr);
        bool hasTokenHash = false;
        if (rc == SQLITE_OK) {
            if (sqlite3_step(st) == SQLITE_ROW)
                hasTokenHash = sqlite3_column_int(st, 0) > 0;
            sqlite3_finalize(st);
        }

        if (!hasTokenHash) {
            // Drop old sessions (all existing sessions are invalidated)
            db.execute("DROP TABLE IF EXISTS sessions;");

            // Recreate sessions with token_hash as PK (raw token never stored)
            db.execute(R"(
                CREATE TABLE sessions (
                    token_hash  TEXT    PRIMARY KEY,
                    user_id     INTEGER NOT NULL REFERENCES app_user(id) ON DELETE CASCADE,
                    created_at  INTEGER NOT NULL,
                    expires_at  INTEGER NOT NULL,
                    revoked     INTEGER NOT NULL DEFAULT 0
                );
            )");
            db.execute("CREATE INDEX IF NOT EXISTS idx_sessions_user_id    ON sessions(user_id);");
            db.execute("CREATE INDEX IF NOT EXISTS idx_sessions_expires_at ON sessions(expires_at);");
            std::cout << "[Schema] Sessions table recreated with token_hash PK. All prior sessions revoked.\n";
        }
    }

    txn.commit();

    // 5. Sync sequences outside the main DDL transaction (requires its own txn)
    IdGenerator::syncFromExisting(db);

    std::cout << "[Schema] Migration v2 -> v3 applied successfully.\n";
}

} // namespace marketsim::db
