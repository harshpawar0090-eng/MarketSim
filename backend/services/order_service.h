#pragma once
// backend/services/order_service.h
//
// Persists orders and fills to the database.
// Wraps broker/execution calls and keeps the DB in sync.
//
// v3 Hardening:
//  - persistExecution() wraps order + fills + ledger + positions in ONE transaction.
//  - Persistent DB-generated order/fill IDs (from id_sequences).
//  - engine_order_id column tracks the MatchingEngine's internal ID.
//  - INSERT (not INSERT OR IGNORE) so ID conflicts raise errors, not silently swallow data.

#include "../db/database.h"
#include "ledger_service.h"
#include "instrument_service.h"

#include "../../Execution/Order.h"
#include "../../Execution/ExecutionService.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace marketsim::services {

struct OrderRecord {
    std::string order_id;        // DB-generated persistent ID (as text)
    int64_t     accountId;
    std::string symbol;
    std::string side;
    std::string orderType;
    std::string status;
    int         requestedQty;
    int         filledQty;
    int         remainingQty;
    std::optional<int64_t> limitPricePaise;
    std::optional<int64_t> triggerPricePaise;
    std::optional<int64_t> avgFillPricePaise;
    int64_t     totalChargesPaise = 0;
    std::string rejectionReason;
    std::string cancellationReason;
    int64_t     submittedAt;
    int64_t     updatedAt;
    std::string idempotencyKey;
    int64_t     engineOrderId = -1; // MatchingEngine internal ID
};

struct FillRecord {
    int64_t     id;
    int64_t     fillId;         // DB-generated persistent fill ID
    std::string orderId;
    int64_t     accountId;
    std::string symbol;
    std::string side;
    int         quantity;
    int64_t     pricePaise;
    int64_t     chargesPaise;
    int64_t     filledAt;
};

class OrderService {
public:
    /// ATOMIC: Persists order + all fills + ledger entries + position updates
    /// in a SINGLE database transaction.
    /// Returns the DB-assigned order_id string.
    /// Throws on any failure (transaction is rolled back automatically).
    std::string persistExecution(db::Database& db,
                                 int64_t accountId,
                                 const execution::OrderReceipt& receipt,
                                 LedgerService& ledger,
                                 InstrumentService& instruments,
                                 const std::string& idempotencyKey = "");

    /// Updates order status in DB (e.g. after cancellation).
    void updateOrderStatus(db::Database& db,
                           const std::string& orderId,
                           const std::string& status,
                           const std::string& reason = "");

    /// Returns true if an idempotency key already exists.
    bool idempotencyKeyExists(db::Database& db, const std::string& key) const;

    std::vector<OrderRecord> getOrders(db::Database& db,
                                       int64_t accountId,
                                       const std::string& statusFilter = "") const;

    std::vector<FillRecord> getFills(db::Database& db,
                                     int64_t accountId,
                                     int limit  = 100,
                                     int offset = 0) const;

    std::optional<OrderRecord> getOrder(db::Database& db,
                                        int64_t accountId,
                                        const std::string& orderId) const;

    /// Look up DB order_id by engine order ID (for cancellation / status updates).
    std::optional<std::string> findOrderIdByEngineId(db::Database& db,
                                                      int64_t engineOrderId) const;

    // Legacy persistence methods kept for compatibility with existing test code.
    // Internally they delegate to persistExecution or use direct inserts.
    void persistOrder(db::Database& db,
                      int64_t accountId,
                      const execution::OrderReceipt& receipt,
                      const std::string& idempotencyKey = "");

    void persistFills(db::Database& db,
                      int64_t accountId,
                      const execution::OrderReceipt& receipt,
                      LedgerService& ledger,
                      InstrumentService& instruments);
};

} // namespace marketsim::services
