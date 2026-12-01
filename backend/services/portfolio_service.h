#pragma once
// backend/services/portfolio_service.h
//
// Persists position state and reconstructs Portfolio from DB on restart.

#include "../db/database.h"
#include "../../portfolio/portfolio.h"

#include <cstdint>
#include <string>
#include <vector>

namespace marketsim::services {

struct PositionRecord {
    int64_t     id;
    int64_t     accountId;
    std::string symbol;
    int         quantity;
    int64_t     avgPricePaise;
    bool        isShort;
    int64_t     realisedPnlPaise;
    int64_t     updatedAt;
};

class PortfolioService {
public:
    /// Applies one fill to the positions table.
    /// isBuy=true: BUY fill (long opens or short closes).
    /// isBuy=false: SELL fill (long closes or short opens).
    /// Must be called within an active transaction.
    void applyFill(db::Database& db,
                   int64_t accountId,
                   const std::string& symbol,
                   int quantity,
                   int64_t pricePaise,
                   bool isBuy);

    /// Restores in-memory portfolio state from persisted fills.
    /// Replays every fill from fills table in chronological order
    /// through portfolio.applyBuyFill / applySellFill.
    void restorePortfolio(db::Database& db,
                          int64_t accountId,
                          portfolio::Portfolio& port);

    /// Returns all current positions (long and short) with quantity > 0.
    std::vector<PositionRecord> getPositions(db::Database& db,
                                             int64_t accountId) const;
};

} // namespace marketsim::services
