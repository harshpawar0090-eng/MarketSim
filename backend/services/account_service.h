#pragma once
// backend/services/account_service.h

#include "../db/database.h"
#include <cstdint>
#include <optional>
#include <string>

namespace marketsim::services {

struct AccountRecord {
    int64_t     id;
    int64_t     userId;
    std::string displayName;
    std::string currency;
    int64_t     initialCapitalPaise;
    int64_t     createdAt;
};

class AccountService {
public:
    /// Creates the single account for user_id=1.
    /// Also records INITIAL_DEPOSIT in the cash ledger.
    /// initialCapitalPaise must be > 0.
    AccountRecord createAccount(db::Database& db,
                                int64_t userId,
                                int64_t initialCapitalPaise,
                                const std::string& displayName = "My Portfolio");

    /// Returns the account for a given user, or nullopt if not set up.
    std::optional<AccountRecord> getAccount(db::Database& db, int64_t userId) const;

    /// Returns the current cash balance from the ledger (sum of all amount_paise).
    int64_t currentCashPaise(db::Database& db, int64_t accountId) const;

    /// Returns the total reserved cash (sum of unreleased RESERVE entries).
    /// A RESERVE entry is "released" when a matching RELEASE entry with the
    /// same reference_id exists.
    int64_t reservedCashPaise(db::Database& db, int64_t accountId) const;
};

} // namespace marketsim::services
