// MarketSim Database Smoke Tests (Phase 2A)
//
// Verifies:
// 1. Database opening, parent directory creation, and connection management.
// 2. Querying SQLite version (SELECT sqlite_version()).
// 3. Foreign key enforcement (PRAGMA foreign_keys = ON).
// 4. Schema version management (PRAGMA user_version).
// 5. Transaction commit and RAII rollback handling.
// 6. Persistence across connection close and reopen.
// 7. In-memory database functionality.
// 8. Stable database path resolution.

#include "../backend/db/database.h"
#include "../backend/db/transaction.h"
#include "../backend/db/db_config.h"

#include <iostream>
#include <string>
#include <filesystem>
#include <stdexcept>

static int g_checks = 0;
static int g_failures = 0;

static void check(bool ok, const std::string& what, int line) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::cout << "  FAIL (line " << line << "): " << what << "\n";
    }
}

#define CHECK(cond) check((cond), #cond, __LINE__)

#define CHECK_THROWS(expr)                                                      \
    do {                                                                        \
        bool threw = false;                                                     \
        try {                                                                   \
            expr;                                                               \
        } catch (const std::exception&) {                                       \
            threw = true;                                                       \
        } catch (...) {                                                         \
            threw = true;                                                       \
        }                                                                       \
        check(threw, "Expected exception from " #expr, __LINE__);              \
    } while (false)

int main() {
    std::cout << "=== MarketSim Phase 2A SQLite Database Smoke Tests ===\n\n";

    // -------------------------------------------------------------------------
    // Test 1: Stable path resolution
    // -------------------------------------------------------------------------
    std::cout << "[Test 1] Stable path resolution...\n";
    {
        auto mem_path = marketsim::db::resolveDatabasePath(":memory:");
        CHECK(mem_path.string() == ":memory:");

        auto default_path = marketsim::db::resolveDatabasePath("data/marketsim.db");
        CHECK(default_path.is_absolute());
        CHECK(default_path.filename().string() == "marketsim.db");
        std::cout << "  Resolved default DB path: " << default_path.string() << "\n";
    }

    // -------------------------------------------------------------------------
    // Test 2: In-memory database opening, SQLite version check
    // -------------------------------------------------------------------------
    std::cout << "\n[Test 2] In-memory database & SQLite version check...\n";
    {
        marketsim::db::Database db;
        CHECK(!db.isOpen());

        db.open(":memory:");
        CHECK(db.isOpen());

        std::string version = db.getSQLiteVersion();
        CHECK(!version.empty());
        CHECK(version.rfind("3.", 0) == 0); // Must start with "3."
        std::cout << "  Actual SQLite version reported: " << version << "\n";

        // Query scalar test
        std::string scalar_val = db.queryScalar("SELECT 42;");
        CHECK(scalar_val == "42");

        db.close();
        CHECK(!db.isOpen());
    }

    // -------------------------------------------------------------------------
    // Test 3: Disk file database, parent directory creation & schema version
    // -------------------------------------------------------------------------
    std::cout << "\n[Test 3] File database, auto directory creation & schema version...\n";
    std::filesystem::path test_db_path = marketsim::db::resolveDatabasePath("data/test_smoke.db");

    // Clean up any leftover from previous runs
    if (std::filesystem::exists(test_db_path)) {
        std::filesystem::remove(test_db_path);
    }
    std::filesystem::path wal_file = test_db_path.string() + "-wal";
    std::filesystem::path shm_file = test_db_path.string() + "-shm";
    if (std::filesystem::exists(wal_file)) std::filesystem::remove(wal_file);
    if (std::filesystem::exists(shm_file)) std::filesystem::remove(shm_file);

    {
        marketsim::db::Database db;
        marketsim::db::DatabaseConfig cfg;
        cfg.db_path = test_db_path.string();
        cfg.target_schema_version = 1;

        db.open(cfg);
        CHECK(db.isOpen());
        CHECK(std::filesystem::exists(test_db_path));

        // Schema version initialized to 1
        int v = db.getUserVersion();
        CHECK(v == 1);

        // Update schema version
        db.setUserVersion(2);
        CHECK(db.getUserVersion() == 2);
        db.setUserVersion(1);
        CHECK(db.getUserVersion() == 1);

        std::cout << "  Database created at: " << test_db_path.string() << "\n";
        std::cout << "  Schema user_version: " << db.getUserVersion() << "\n";
    }

    // -------------------------------------------------------------------------
    // Test 4: Foreign key enforcement
    // -------------------------------------------------------------------------
    std::cout << "\n[Test 4] Foreign key enforcement...\n";
    {
        marketsim::db::Database db;
        db.open(test_db_path.string());

        // Verify foreign_keys pragma is enabled
        int fk_status = db.queryScalarInt("PRAGMA foreign_keys;");
        CHECK(fk_status == 1);

        db.execute("CREATE TABLE test_parent (id INTEGER PRIMARY KEY, name TEXT);");
        db.execute("CREATE TABLE test_child (id INTEGER PRIMARY KEY, parent_id INTEGER REFERENCES test_parent(id));");

        // Insert into child with non-existent parent must fail
        CHECK_THROWS(db.execute("INSERT INTO test_child (id, parent_id) VALUES (1, 999);"));

        // Insert into parent first, then into child must succeed
        db.execute("INSERT INTO test_parent (id, name) VALUES (10, 'Alpha');");
        db.execute("INSERT INTO test_child (id, parent_id) VALUES (1, 10);");

        CHECK(db.queryScalarInt("SELECT COUNT(*) FROM test_child;") == 1);
        std::cout << "  Foreign key constraint enforcement verified successfully.\n";
    }

    // -------------------------------------------------------------------------
    // Test 5: Transactions — Commit and RAII Rollback
    // -------------------------------------------------------------------------
    std::cout << "\n[Test 5] Transactions: Commit & RAII Rollback...\n";
    {
        marketsim::db::Database db;
        db.open(test_db_path.string());

        db.execute("CREATE TABLE test_txn (id INTEGER PRIMARY KEY, title TEXT);");

        // 5a. Explicit commit
        {
            marketsim::db::Transaction txn(db);
            CHECK(txn.isActive());
            db.execute("INSERT INTO test_txn (id, title) VALUES (100, 'Committed Row');");
            txn.commit();
            CHECK(!txn.isActive());
            CHECK(txn.isCommitted());
        }
        CHECK(db.queryScalarInt("SELECT COUNT(*) FROM test_txn WHERE id = 100;") == 1);

        // 5b. RAII rollback (destruction without commit)
        {
            marketsim::db::Transaction txn(db);
            CHECK(txn.isActive());
            db.execute("INSERT INTO test_txn (id, title) VALUES (200, 'Uncommitted Row');");
            // txn goes out of scope without commit() -> automatic rollback
        }
        CHECK(db.queryScalarInt("SELECT COUNT(*) FROM test_txn WHERE id = 200;") == 0);

        // 5c. Explicit rollback
        {
            marketsim::db::Transaction txn(db);
            db.execute("INSERT INTO test_txn (id, title) VALUES (300, 'Explicit Rollback');");
            txn.rollback();
            CHECK(!txn.isActive());
        }
        CHECK(db.queryScalarInt("SELECT COUNT(*) FROM test_txn WHERE id = 300;") == 0);

        std::cout << "  Transactions (commit, RAII auto-rollback, explicit rollback) verified.\n";
    }

    // -------------------------------------------------------------------------
    // Test 6: Reopening database and data persistence
    // -------------------------------------------------------------------------
    std::cout << "\n[Test 6] Reopening database & persistence verification...\n";
    {
        // Close and open a completely new Database instance
        marketsim::db::Database db2;
        CHECK(!db2.isOpen());
        db2.open(test_db_path.string());
        CHECK(db2.isOpen());

        // Verify previously committed data survived reopening
        std::string title = db2.queryScalar("SELECT title FROM test_txn WHERE id = 100;");
        CHECK(title == "Committed Row");

        // Verify uncommitted rows did not survive
        CHECK(db2.queryScalarInt("SELECT COUNT(*) FROM test_txn WHERE id = 200;") == 0);

        // Verify schema version survived reopening
        CHECK(db2.getUserVersion() == 1);

        // Verify table existence helper
        CHECK(db2.tableExists("test_txn"));
        CHECK(db2.tableExists("test_parent"));
        CHECK(!db2.tableExists("non_existent_table"));

        db2.close();
        CHECK(!db2.isOpen());

        std::cout << "  Database reopened: persisted data, tables, and schema version intact.\n";
    }

    // Clean up smoke test database
    try {
        std::filesystem::remove(test_db_path);
        if (std::filesystem::exists(wal_file)) std::filesystem::remove(wal_file);
        if (std::filesystem::exists(shm_file)) std::filesystem::remove(shm_file);
    } catch (...) {}

    // -------------------------------------------------------------------------
    // Summary
    // -------------------------------------------------------------------------
    std::cout << "\n--------------------------------------------------\n";
    std::cout << g_checks << " checks, " << g_failures << " failed\n";
    if (g_failures == 0) {
        std::cout << "ALL DATABASE SMOKE TESTS PASSED\n";
    } else {
        std::cout << "SOME TESTS FAILED!\n";
    }

    return g_failures == 0 ? 0 : 1;
}
