// backend/db/id_generator.cpp
//
// Persistent SQLite-backed ID sequences.
// Each call to nextId() does an atomic UPDATE + SELECT inside a
// BEGIN IMMEDIATE transaction so concurrent readers cannot race.

#include "id_generator.h"
#include "transaction.h"
#include "../vendor/sqlite/sqlite3.h"

#include <memory>
#include <stdexcept>

namespace marketsim::db {

int64_t IdGenerator::nextId(Database& db, const std::string& name) {
    bool inTxn = (sqlite3_get_autocommit(db.getHandle()) == 0);
    std::unique_ptr<Transaction> txn;
    if (!inTxn) {
        txn = std::make_unique<Transaction>(db);
    }

    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "UPDATE id_sequences SET next_val = next_val + 1 "
        "WHERE name = ? RETURNING next_val - 1;";
    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK)
        throw std::runtime_error(std::string("IdGenerator prepare: ") + sqlite3_errmsg(db.getHandle()));

    sqlite3_bind_text(stmt, 1, name.c_str(), -1, SQLITE_STATIC);
    rc = sqlite3_step(stmt);
    if (rc != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        throw std::runtime_error("IdGenerator: sequence '" + name + "' not found in id_sequences table");
    }

    int64_t id = sqlite3_column_int64(stmt, 0);
    sqlite3_finalize(stmt);

    if (txn) {
        txn->commit();
    }
    return id;
}

int64_t IdGenerator::peekId(Database& db, const std::string& name) {
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "SELECT next_val FROM id_sequences WHERE name = ? LIMIT 1;";
    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return 1;

    sqlite3_bind_text(stmt, 1, name.c_str(), -1, SQLITE_STATIC);
    rc = sqlite3_step(stmt);
    int64_t val = 1;
    if (rc == SQLITE_ROW) {
        val = sqlite3_column_int64(stmt, 0);
    }
    sqlite3_finalize(stmt);
    return val;
}

void IdGenerator::updateId(Database& db, const std::string& name, int64_t id) {
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "UPDATE id_sequences SET next_val = MAX(next_val, ?) WHERE name = ?;";
    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return;

    sqlite3_bind_int64(stmt, 1, id);
    sqlite3_bind_text(stmt, 2, name.c_str(), -1, SQLITE_STATIC);
    sqlite3_step(stmt);
    sqlite3_finalize(stmt);
}

int64_t IdGenerator::nextOrderId(Database& db) {
    return nextId(db, "order_id");
}

int64_t IdGenerator::nextFillId(Database& db) {
    return nextId(db, "fill_id");
}

int64_t IdGenerator::peekNextOrderId(Database& db) {
    return peekId(db, "order_id");
}

int64_t IdGenerator::peekNextFillId(Database& db) {
    return peekId(db, "fill_id");
}

void IdGenerator::updateNextOrderId(Database& db, int64_t id) {
    updateId(db, "order_id", id);
}

void IdGenerator::updateNextFillId(Database& db, int64_t id) {
    updateId(db, "fill_id", id);
}

void IdGenerator::syncFromExisting(Database& db) {
    // MAX order id (stored as TEXT of a number)
    sqlite3_stmt* stmt = nullptr;
    const char* sqlOrd =
        "SELECT COALESCE(MAX(CAST(order_id AS INTEGER)), 0) FROM orders;";
    int rc = sqlite3_prepare_v2(db.getHandle(), sqlOrd, -1, &stmt, nullptr);
    if (rc == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            int64_t maxOrd = sqlite3_column_int64(stmt, 0);
            sqlite3_finalize(stmt);

            stmt = nullptr;
            const char* upd =
                "UPDATE id_sequences SET next_val = MAX(next_val, ?) WHERE name = 'order_id';";
            rc = sqlite3_prepare_v2(db.getHandle(), upd, -1, &stmt, nullptr);
            if (rc == SQLITE_OK) {
                sqlite3_bind_int64(stmt, 1, maxOrd + 1);
                sqlite3_step(stmt);
                sqlite3_finalize(stmt);
            }
        } else {
            sqlite3_finalize(stmt);
        }
    }

    // MAX fill id
    stmt = nullptr;
    const char* sqlFill = "SELECT COALESCE(MAX(fill_id), 0) FROM fills;";
    rc = sqlite3_prepare_v2(db.getHandle(), sqlFill, -1, &stmt, nullptr);
    if (rc == SQLITE_OK) {
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            int64_t maxFill = sqlite3_column_int64(stmt, 0);
            sqlite3_finalize(stmt);

            stmt = nullptr;
            const char* upd =
                "UPDATE id_sequences SET next_val = MAX(next_val, ?) WHERE name = 'fill_id';";
            rc = sqlite3_prepare_v2(db.getHandle(), upd, -1, &stmt, nullptr);
            if (rc == SQLITE_OK) {
                sqlite3_bind_int64(stmt, 1, maxFill + 1);
                sqlite3_step(stmt);
                sqlite3_finalize(stmt);
            }
        } else {
            sqlite3_finalize(stmt);
        }
    }
}

} // namespace marketsim::db
