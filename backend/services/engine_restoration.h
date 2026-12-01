#pragma once
// backend/services/engine_restoration.h
//
// Restores open orders (ACCEPTED, PARTIAL, PENDING) from the database into
// the in-memory execution engine on application startup.
//
// Called from AppState::initialize() after restorePortfolio() so that the
// order book reflects the state at shutdown.
//
// This path bypasses normal order validation and persistence because:
//  - Risk checks were already passed when orders were originally placed.
//  - Cash/position state is already restored from fills.
//  - Re-running through the normal API would create duplicate DB records.

#include "../db/database.h"
#include "../../Execution/ExecutionService.h"

#include <cstdint>

namespace marketsim::services {

class EngineRestoration {
public:
    /// Reads all open orders (status ACCEPTED, PARTIAL, PENDING) from the
    /// database and injects them directly into the execution engine without
    /// triggering persistence or risk checks again.
    ///
    /// @param db        Open database connection.
    /// @param accountId The single trading account ID.
    /// @param engine    The ExecutionService to inject orders into.
    ///
    /// @returns Number of orders restored.
    int restoreOrders(db::Database& db,
                      int64_t accountId,
                      execution::ExecutionService& engine);
};

} // namespace marketsim::services
