// backend/services/account_service.cpp

#include "account_service.h"
#include "../db/transaction.h"
#include "../vendor/sqlite/sqlite3.h"

#include <ctime>
#include <stdexcept>

namespace marketsim::services {

AccountRecord AccountService::createAccount(db::Database& db,
                                            int64_t userId,
                                            int64_t initialCapitalPaise,
                                            const std::string& displayName) {
    if (initialCapitalPaise <= 0)
        throw std::runtime_error("Initial capital must be positive.");

    int64_t now = static_cast<int64_t>(std::time(nullptr));

    db::Transaction txn(db);

    // Insert account (id=1 enforced by CHECK in schema)
    {
        sqlite3_stmt* stmt = nullptr;
        const char* sql =
            "INSERT INTO account(id, user_id, display_name, currency, "
            "initial_capital_paise, created_at, updated_at) "
            "VALUES(1, ?, ?, 'INR', ?, ?, ?);";
        int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
        if (rc != SQLITE_OK)
            throw std::runtime_error(std::string("Prepare createAccount: ")
                                     + sqlite3_errmsg(db.getHandle()));
        sqlite3_bind_int64(stmt, 1, userId);
        sqlite3_bind_text(stmt, 2, displayName.c_str(), -1, SQLITE_STATIC);
        sqlite3_bind_int64(stmt, 3, initialCapitalPaise);
        sqlite3_bind_int64(stmt, 4, now);
        sqlite3_bind_int64(stmt, 5, now);
        rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        if (rc != SQLITE_DONE)
            throw std::runtime_error(std::string("Insert account failed: ")
                                     + sqlite3_errmsg(db.getHandle()));
    }

    // Record initial deposit in cash_ledger
    {
        sqlite3_stmt* stmt = nullptr;
        const char* sql =
            "INSERT INTO cash_ledger(account_id, entry_type, amount_paise, "
            "balance_after_paise, reference_id, description, created_at) "
            "VALUES(1, 'INITIAL_DEPOSIT', ?, ?, 'SETUP', "
            "'Initial virtual capital deposit', ?);";
        int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
        if (rc != SQLITE_OK)
            throw std::runtime_error(std::string("Prepare ledger insert: ")
                                     + sqlite3_errmsg(db.getHandle()));
        sqlite3_bind_int64(stmt, 1, initialCapitalPaise);
        sqlite3_bind_int64(stmt, 2, initialCapitalPaise);
        sqlite3_bind_int64(stmt, 3, now);
        rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        if (rc != SQLITE_DONE)
            throw std::runtime_error(std::string("Insert initial ledger entry failed: ")
                                     + sqlite3_errmsg(db.getHandle()));
    }

    txn.commit();

    return AccountRecord{1, userId, displayName, "INR", initialCapitalPaise, now};
}

std::optional<AccountRecord> AccountService::getAccount(db::Database& db,
                                                        int64_t userId) const {
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT id, user_id, display_name, currency, initial_capital_paise, created_at "
        "FROM account WHERE user_id = ? LIMIT 1;";
    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return std::nullopt;

    sqlite3_bind_int64(stmt, 1, userId);
    rc = sqlite3_step(stmt);
    if (rc != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        return std::nullopt;
    }

    AccountRecord a;
    a.id                   = sqlite3_column_int64(stmt, 0);
    a.userId               = sqlite3_column_int64(stmt, 1);
    const char* dn         = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
    a.displayName          = dn ? dn : "";
    const char* cur        = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 3));
    a.currency             = cur ? cur : "INR";
    a.initialCapitalPaise  = sqlite3_column_int64(stmt, 4);
    a.createdAt            = sqlite3_column_int64(stmt, 5);
    sqlite3_finalize(stmt);

    return a;
}

int64_t AccountService::currentCashPaise(db::Database& db, int64_t accountId) const {
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT COALESCE(SUM(amount_paise), 0) FROM cash_ledger WHERE account_id = ?;";
    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return 0;
    sqlite3_bind_int64(stmt, 1, accountId);
    rc = sqlite3_step(stmt);
    int64_t balance = (rc == SQLITE_ROW) ? sqlite3_column_int64(stmt, 0) : 0;
    sqlite3_finalize(stmt);
    return balance;
}

int64_t AccountService::reservedCashPaise(db::Database& db, int64_t accountId) const {
    // Reserved = sum of RESERVE entries not yet matched by RELEASE entries.
    // We track it via the engine's reservedCash() at runtime; for DB purposes
    // we sum all RESERVE entries and subtract matching RELEASE entries.
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT "
        "  COALESCE(SUM(CASE WHEN entry_type = 'RESERVE'  THEN amount_paise ELSE 0 END), 0) + "
        "  COALESCE(SUM(CASE WHEN entry_type = 'RELEASE'  THEN amount_paise ELSE 0 END), 0) "
        "FROM cash_ledger WHERE account_id = ? "
        "AND entry_type IN ('RESERVE', 'RELEASE');";
    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return 0;
    sqlite3_bind_int64(stmt, 1, accountId);
    rc = sqlite3_step(stmt);
    int64_t reserved = (rc == SQLITE_ROW) ? sqlite3_column_int64(stmt, 0) : 0;
    sqlite3_finalize(stmt);
    // RESERVE amounts are negative (cash goes out), so negate to get positive reserved value
    return -reserved; // returns positive paise amount
}

} // namespace marketsim::services
