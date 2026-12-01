// backend/services/ledger_service.cpp

#include "ledger_service.h"
#include "../vendor/sqlite/sqlite3.h"

#include <ctime>
#include <stdexcept>

namespace marketsim::services {

int64_t LedgerService::recordEntry(db::Database& db,
                                   int64_t accountId,
                                   const std::string& entryType,
                                   int64_t amountPaise,
                                   const std::string& referenceId,
                                   const std::string& description) {
    // Compute running balance
    int64_t currentBalance = computeBalance(db, accountId);
    int64_t balanceAfter   = currentBalance + amountPaise;
    int64_t now            = static_cast<int64_t>(std::time(nullptr));

    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "INSERT INTO cash_ledger(account_id, entry_type, amount_paise, "
        "balance_after_paise, reference_id, description, created_at) "
        "VALUES(?, ?, ?, ?, ?, ?, ?);";
    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK)
        throw std::runtime_error(std::string("Prepare ledger insert: ")
                                 + sqlite3_errmsg(db.getHandle()));

    sqlite3_bind_int64(stmt, 1, accountId);
    sqlite3_bind_text(stmt, 2, entryType.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_int64(stmt, 3, amountPaise);
    sqlite3_bind_int64(stmt, 4, balanceAfter);
    if (!referenceId.empty())
        sqlite3_bind_text(stmt, 5, referenceId.c_str(), -1, SQLITE_STATIC);
    else
        sqlite3_bind_null(stmt, 5);
    sqlite3_bind_text(stmt, 6, description.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_int64(stmt, 7, now);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE)
        throw std::runtime_error(std::string("Insert cash_ledger failed: ")
                                 + sqlite3_errmsg(db.getHandle()));

    return sqlite3_last_insert_rowid(db.getHandle());
}

std::vector<LedgerEntry> LedgerService::getHistory(db::Database& db,
                                                    int64_t accountId,
                                                    int limit,
                                                    int offset) const {
    std::vector<LedgerEntry> result;
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT id, account_id, entry_type, amount_paise, balance_after_paise, "
        "reference_id, description, created_at "
        "FROM cash_ledger WHERE account_id = ? "
        "ORDER BY id DESC LIMIT ? OFFSET ?;";
    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return result;

    sqlite3_bind_int64(stmt, 1, accountId);
    sqlite3_bind_int(stmt, 2, limit);
    sqlite3_bind_int(stmt, 3, offset);

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        LedgerEntry e;
        e.id                = sqlite3_column_int64(stmt, 0);
        e.accountId         = sqlite3_column_int64(stmt, 1);
        const char* et      = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        e.entryType         = et ? et : "";
        e.amountPaise       = sqlite3_column_int64(stmt, 3);
        e.balanceAfterPaise = sqlite3_column_int64(stmt, 4);
        const char* refPtr  = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 5));
        e.referenceId       = refPtr ? refPtr : "";
        const char* descPtr = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 6));
        e.description       = descPtr ? descPtr : "";
        e.createdAt         = sqlite3_column_int64(stmt, 7);
        result.push_back(std::move(e));
    }
    sqlite3_finalize(stmt);
    return result;
}

int64_t LedgerService::computeBalance(db::Database& db, int64_t accountId) const {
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

} // namespace marketsim::services
