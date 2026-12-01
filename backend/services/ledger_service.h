#pragma once
// backend/services/ledger_service.h

#include "../db/database.h"
#include "../db/transaction.h"

#include <cstdint>
#include <string>
#include <vector>

namespace marketsim::services {

struct LedgerEntry {
    int64_t     id;
    int64_t     accountId;
    std::string entryType;
    int64_t     amountPaise;        // positive = credit, negative = debit
    int64_t     balanceAfterPaise;
    std::string referenceId;
    std::string description;
    int64_t     createdAt;
};

class LedgerService {
public:
    /// Records a ledger entry within an existing transaction.
    /// amountPaise: positive = credit (cash in), negative = debit (cash out).
    /// Returns the new ledger entry id.
    int64_t recordEntry(db::Database& db,
                        int64_t accountId,
                        const std::string& entryType,
                        int64_t amountPaise,
                        const std::string& referenceId,
                        const std::string& description);

    /// Returns the full ledger history, newest first.
    std::vector<LedgerEntry> getHistory(db::Database& db,
                                        int64_t accountId,
                                        int limit  = 100,
                                        int offset = 0) const;

    /// Returns the current balance from the ledger (sum of all amount_paise).
    int64_t computeBalance(db::Database& db, int64_t accountId) const;
};

} // namespace marketsim::services
