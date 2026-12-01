// backend/services/order_service.cpp
//
// v3 Hardening:
//  - persistExecution(): SINGLE atomic transaction for order + fills + ledger + positions.
//  - Persistent unique order and fill IDs aligned with engine IDs.
//  - SQLite id_sequences tracks and advances next_val to guarantee uniqueness across restarts.
//  - Strict INSERT (no INSERT OR IGNORE) ensures ID collisions fail immediately.
//  - engine_order_id tracks the engine's internal OrderId.

#include "order_service.h"
#include "portfolio_service.h"
#include "../db/transaction.h"
#include "../db/id_generator.h"
#include "../vendor/sqlite/sqlite3.h"

#include <cmath>
#include <ctime>
#include <stdexcept>

namespace marketsim::services {

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
static std::string sideStr(execution::OrderSide s) {
    return s == execution::OrderSide::Buy ? "BUY" : "SELL";
}

static std::string typeStr(execution::OrderType t) {
    switch (t) {
        case execution::OrderType::Market:     return "MARKET";
        case execution::OrderType::Limit:      return "LIMIT";
        case execution::OrderType::Stop:       return "STOP";
        case execution::OrderType::StopLoss:   return "STOP_LOSS";
        case execution::OrderType::TakeProfit: return "TAKE_PROFIT";
        case execution::OrderType::StopLimit:  return "STOP_LIMIT";
        default:                               return "UNKNOWN";
    }
}

static std::string statusStr(execution::OrderStatus s) {
    switch (s) {
        case execution::OrderStatus::New:              return "ACCEPTED";
        case execution::OrderStatus::PartiallyFilled:  return "PARTIAL";
        case execution::OrderStatus::Filled:           return "FILLED";
        case execution::OrderStatus::Cancelled:        return "CANCELLED";
        case execution::OrderStatus::WaitingForTrigger:return "PENDING";
        default:                                       return "UNKNOWN";
    }
}

static int64_t doubleToPaise(double v) {
    return static_cast<int64_t>(std::llround(v * 100.0));
}

static std::string formatPaiseStr(int64_t paise) {
    int64_t r = std::abs(paise) / 100;
    int64_t p = std::abs(paise) % 100;
    return std::to_string(r) + "." + (p < 10 ? "0" : "") + std::to_string(p);
}

// ---------------------------------------------------------------------------
// persistExecution — ATOMIC single transaction
// ---------------------------------------------------------------------------
std::string OrderService::persistExecution(db::Database& db,
                                            int64_t accountId,
                                            const execution::OrderReceipt& receipt,
                                            LedgerService& ledger,
                                            InstrumentService& instruments,
                                            const std::string& idempotencyKey) {
    const auto& o = receipt.order;
    std::string oid = std::to_string(o.id());
    int64_t engineId = static_cast<int64_t>(o.id());

    int64_t now = static_cast<int64_t>(std::time(nullptr));
    std::string status = statusStr(o.status());

    int64_t limitPaise   = (o.limitPrice()  > 0.0) ? doubleToPaise(o.limitPrice())  : 0;
    int64_t triggerPaise = (o.stopPrice()   > 0.0) ? doubleToPaise(o.stopPrice())   : 0;
    int64_t avgPaise     = (receipt.filledQuantity() > 0)
                           ? doubleToPaise(receipt.averagePrice()) : 0;

    std::string ikey = idempotencyKey.empty() ? ("auto-" + oid) : idempotencyKey;

    // Ensure symbol exists
    instruments.ensureInstrument(db, o.symbol());

    // ONE atomic transaction: order + fills + ledger + positions + sequence updates
    db::Transaction txn(db);

    // ---- 1. Insert order record ----
    {
        sqlite3_stmt* stmt = nullptr;
        const char* sql =
            "INSERT INTO orders("
            "  order_id, account_id, symbol, side, order_type, status, "
            "  requested_qty, filled_qty, remaining_qty, "
            "  limit_price_paise, trigger_price_paise, avg_fill_price_paise, "
            "  total_charges_paise, submitted_at, updated_at, idempotency_key, engine_order_id"
            ") VALUES(?,?,?,?,?,?,?,?,?,?,?,?,0,?,?,?,?);";

        int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
        if (rc != SQLITE_OK)
            throw std::runtime_error(std::string("Prepare persistExecution(order): ")
                                     + sqlite3_errmsg(db.getHandle()));

        sqlite3_bind_text(stmt, 1,  oid.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 2, accountId);
        sqlite3_bind_text(stmt, 3,  o.symbol().c_str(), -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 4,  sideStr(o.side()).c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 5,  typeStr(o.type()).c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 6,  status.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int(stmt, 7,   o.quantity());
        sqlite3_bind_int(stmt, 8,   o.filledQuantity());
        sqlite3_bind_int(stmt, 9,   o.remainingQuantity());
        if (limitPaise > 0)   sqlite3_bind_int64(stmt, 10, limitPaise);
        else                  sqlite3_bind_null(stmt, 10);
        if (triggerPaise > 0) sqlite3_bind_int64(stmt, 11, triggerPaise);
        else                  sqlite3_bind_null(stmt, 11);
        if (avgPaise > 0)     sqlite3_bind_int64(stmt, 12, avgPaise);
        else                  sqlite3_bind_null(stmt, 12);
        sqlite3_bind_int64(stmt, 13, now);
        sqlite3_bind_int64(stmt, 14, now);
        sqlite3_bind_text(stmt, 15, ikey.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 16, engineId);

        rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        if (rc != SQLITE_DONE)
            throw std::runtime_error(std::string("Insert order failed: ")
                                     + sqlite3_errmsg(db.getHandle())
                                     + " (order_id=" + oid + ")");
    }

    // Keep persistent order sequence ahead of engine
    db::IdGenerator::updateNextOrderId(db, engineId + 1);

    bool isBuy = (o.side() == execution::OrderSide::Buy);

    // ---- 2 & 3. Insert fills + ledger entries + positions ----
    for (const auto& fill : receipt.fills) {
        bool isUserFill = (fill.buyParticipant  == execution::kUserId &&  isBuy) ||
                          (fill.sellParticipant == execution::kUserId && !isBuy);
        if (!isUserFill) continue;

        int64_t dbFillId = static_cast<int64_t>(fill.fillId);
        int64_t pricePaise = doubleToPaise(fill.price);
        int64_t totalValue = pricePaise * fill.quantity;

        // Insert fill
        {
            sqlite3_stmt* stmt = nullptr;
            const char* sql =
                "INSERT INTO fills("
                "fill_id, order_id, account_id, symbol, side, quantity, price_paise, "
                "charges_paise, filled_at) VALUES(?,?,?,?,?,?,?,0,?);";
            int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
            if (rc != SQLITE_OK)
                throw std::runtime_error("Prepare fill insert failed");

            sqlite3_bind_int64(stmt, 1, dbFillId);
            sqlite3_bind_text(stmt, 2, oid.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int64(stmt, 3, accountId);
            sqlite3_bind_text(stmt, 4, o.symbol().c_str(), -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 5, sideStr(o.side()).c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int(stmt, 6, fill.quantity);
            sqlite3_bind_int64(stmt, 7, pricePaise);
            sqlite3_bind_int64(stmt, 8, (int64_t)fill.timestamp);

            rc = sqlite3_step(stmt);
            sqlite3_finalize(stmt);
            if (rc != SQLITE_DONE)
                throw std::runtime_error(std::string("Insert fill failed: ")
                                         + sqlite3_errmsg(db.getHandle()));
        }

        db::IdGenerator::updateNextFillId(db, dbFillId + 1);

        // Ledger entry
        std::string desc = (isBuy ? "BUY " : "SELL ")
            + std::to_string(fill.quantity) + " " + o.symbol()
            + " @ INR " + formatPaiseStr(pricePaise);

        ledger.recordEntry(db, accountId,
                           isBuy ? "BUY" : "SELL",
                           isBuy ? -totalValue : totalValue,
                           oid, desc);

        // Position update
        PortfolioService ps;
        ps.applyFill(db, accountId, o.symbol(), fill.quantity, pricePaise, isBuy);
    }

    // ---- 4. Update order record (filled/partial status, avg price) ----
    if (!receipt.fills.empty()) {
        int64_t updAvgPaise = (o.filledQuantity() > 0)
                              ? doubleToPaise(receipt.averagePrice()) : 0;
        sqlite3_stmt* stmt = nullptr;
        const char* sql =
            "UPDATE orders SET status=?, filled_qty=?, remaining_qty=?, "
            "avg_fill_price_paise=?, updated_at=?, "
            "filled_at = CASE WHEN ? = 'FILLED' THEN ? ELSE filled_at END "
            "WHERE order_id=?;";
        int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
        if (rc == SQLITE_OK) {
            std::string st = statusStr(o.status());
            sqlite3_bind_text(stmt, 1, st.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int(stmt, 2, o.filledQuantity());
            sqlite3_bind_int(stmt, 3, o.remainingQuantity());
            if (updAvgPaise > 0) sqlite3_bind_int64(stmt, 4, updAvgPaise);
            else                 sqlite3_bind_null(stmt, 4);
            sqlite3_bind_int64(stmt, 5, now);
            sqlite3_bind_text(stmt, 6, st.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int64(stmt, 7, now);
            sqlite3_bind_text(stmt, 8, oid.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    }

    txn.commit();
    return oid;
}

// ---------------------------------------------------------------------------
// Legacy persistOrder (kept for backward compatibility with existing tests)
// ---------------------------------------------------------------------------
void OrderService::persistOrder(db::Database& db,
                                int64_t accountId,
                                const execution::OrderReceipt& receipt,
                                const std::string& idempotencyKey) {
    const auto& o = receipt.order;
    std::string oid = std::to_string(o.id());
    int64_t engineId = static_cast<int64_t>(o.id());

    int64_t now     = static_cast<int64_t>(std::time(nullptr));
    std::string status = statusStr(o.status());

    int64_t limitPaise   = (o.limitPrice()  > 0.0) ? doubleToPaise(o.limitPrice())  : 0;
    int64_t triggerPaise = (o.stopPrice()   > 0.0) ? doubleToPaise(o.stopPrice())   : 0;
    int64_t avgPaise     = (receipt.filledQuantity() > 0)
                           ? doubleToPaise(receipt.averagePrice()) : 0;

    std::string ikey = idempotencyKey.empty() ? ("auto-" + oid) : idempotencyKey;

    db::Transaction txn(db);

    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "INSERT INTO orders("
        "  order_id, account_id, symbol, side, order_type, status, "
        "  requested_qty, filled_qty, remaining_qty, "
        "  limit_price_paise, trigger_price_paise, avg_fill_price_paise, "
        "  total_charges_paise, submitted_at, updated_at, idempotency_key, engine_order_id"
        ") VALUES(?,?,?,?,?,?,?,?,?,?,?,?,0,?,?,?,?);";

    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK)
        throw std::runtime_error(std::string("Prepare persistOrder: ")
                                 + sqlite3_errmsg(db.getHandle()));

    sqlite3_bind_text(stmt, 1,  oid.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 2, accountId);
    sqlite3_bind_text(stmt, 3,  o.symbol().c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 4,  sideStr(o.side()).c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 5,  typeStr(o.type()).c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6,  status.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 7,   o.quantity());
    sqlite3_bind_int(stmt, 8,   o.filledQuantity());
    sqlite3_bind_int(stmt, 9,   o.remainingQuantity());
    if (limitPaise > 0)   sqlite3_bind_int64(stmt, 10, limitPaise);
    else                  sqlite3_bind_null(stmt, 10);
    if (triggerPaise > 0) sqlite3_bind_int64(stmt, 11, triggerPaise);
    else                  sqlite3_bind_null(stmt, 11);
    if (avgPaise > 0)     sqlite3_bind_int64(stmt, 12, avgPaise);
    else                  sqlite3_bind_null(stmt, 12);
    sqlite3_bind_int64(stmt, 13, now);
    sqlite3_bind_int64(stmt, 14, now);
    sqlite3_bind_text(stmt, 15, ikey.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 16, engineId);

    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE)
        throw std::runtime_error(std::string("Insert order failed: ")
                                 + sqlite3_errmsg(db.getHandle()));

    db::IdGenerator::updateNextOrderId(db, engineId + 1);

    txn.commit();
}

// ---------------------------------------------------------------------------
// Legacy persistFills (kept for backward compatibility with existing tests)
// ---------------------------------------------------------------------------
void OrderService::persistFills(db::Database& db,
                                int64_t accountId,
                                const execution::OrderReceipt& receipt,
                                LedgerService& ledger,
                                InstrumentService& instruments) {
    if (receipt.fills.empty()) return;

    const auto& o = receipt.order;
    std::string oid = std::to_string(o.id());

    bool isBuy = (o.side() == execution::OrderSide::Buy);
    int64_t now = static_cast<int64_t>(std::time(nullptr));

    db::Transaction txn(db);

    instruments.ensureInstrument(db, o.symbol());

    for (const auto& fill : receipt.fills) {
        bool isUserFill = (fill.buyParticipant  == execution::kUserId &&  isBuy) ||
                          (fill.sellParticipant == execution::kUserId && !isBuy);
        if (!isUserFill) continue;

        int64_t dbFillId = static_cast<int64_t>(fill.fillId);
        int64_t pricePaise = doubleToPaise(fill.price);
        int64_t totalValue = pricePaise * fill.quantity;

        {
            sqlite3_stmt* stmt = nullptr;
            const char* sql =
                "INSERT INTO fills("
                "fill_id, order_id, account_id, symbol, side, quantity, price_paise, "
                "charges_paise, filled_at) VALUES(?,?,?,?,?,?,?,0,?);";
            int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
            if (rc != SQLITE_OK) continue;

            sqlite3_bind_int64(stmt, 1, dbFillId);
            sqlite3_bind_text(stmt, 2, oid.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int64(stmt, 3, accountId);
            sqlite3_bind_text(stmt, 4, o.symbol().c_str(), -1, SQLITE_STATIC);
            sqlite3_bind_text(stmt, 5, sideStr(o.side()).c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int(stmt, 6, fill.quantity);
            sqlite3_bind_int64(stmt, 7, pricePaise);
            sqlite3_bind_int64(stmt, 8, (int64_t)fill.timestamp);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }

        db::IdGenerator::updateNextFillId(db, dbFillId + 1);

        std::string desc = (isBuy ? "BUY " : "SELL ")
            + std::to_string(fill.quantity) + " " + o.symbol()
            + " @ INR " + formatPaiseStr(pricePaise);
        ledger.recordEntry(db, accountId,
                           isBuy ? "BUY" : "SELL",
                           isBuy ? -totalValue : totalValue,
                           oid, desc);

        PortfolioService ps;
        ps.applyFill(db, accountId, o.symbol(), fill.quantity, pricePaise, isBuy);
    }

    // Update order record
    int64_t avgPaise = (o.filledQuantity() > 0)
                       ? doubleToPaise(receipt.averagePrice()) : 0;
    {
        sqlite3_stmt* stmt = nullptr;
        const char* sql =
            "UPDATE orders SET status=?, filled_qty=?, remaining_qty=?, "
            "avg_fill_price_paise=?, updated_at=?, "
            "filled_at = CASE WHEN ? = 'FILLED' THEN ? ELSE filled_at END "
            "WHERE order_id=?;";
        int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
        if (rc == SQLITE_OK) {
            std::string st = statusStr(o.status());
            sqlite3_bind_text(stmt, 1, st.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int(stmt, 2, o.filledQuantity());
            sqlite3_bind_int(stmt, 3, o.remainingQuantity());
            if (avgPaise > 0) sqlite3_bind_int64(stmt, 4, avgPaise);
            else              sqlite3_bind_null(stmt, 4);
            sqlite3_bind_int64(stmt, 5, now);
            sqlite3_bind_text(stmt, 6, st.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_bind_int64(stmt, 7, now);
            sqlite3_bind_text(stmt, 8, oid.c_str(), -1, SQLITE_TRANSIENT);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    }

    txn.commit();
}

// ---------------------------------------------------------------------------
// updateOrderStatus
// ---------------------------------------------------------------------------
void OrderService::updateOrderStatus(db::Database& db,
                                     const std::string& orderId,
                                     const std::string& status,
                                     const std::string& reason) {
    int64_t now = static_cast<int64_t>(std::time(nullptr));
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "UPDATE orders SET status=?, cancellation_reason=?, "
        "cancelled_at = CASE WHEN ? = 'CANCELLED' THEN ? ELSE cancelled_at END, "
        "updated_at=? WHERE order_id=?;";
    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return;

    sqlite3_bind_text(stmt, 1, status.c_str(), -1, SQLITE_TRANSIENT);
    if (!reason.empty())
        sqlite3_bind_text(stmt, 2, reason.c_str(), -1, SQLITE_TRANSIENT);
    else
        sqlite3_bind_null(stmt, 2);
    sqlite3_bind_text(stmt, 3, status.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 4, now);
    sqlite3_bind_int64(stmt, 5, now);
    sqlite3_bind_text(stmt, 6, orderId.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_step(stmt);
    sqlite3_finalize(stmt);
}

// ---------------------------------------------------------------------------
// idempotencyKeyExists
// ---------------------------------------------------------------------------
bool OrderService::idempotencyKeyExists(db::Database& db, const std::string& key) const {
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "SELECT 1 FROM orders WHERE idempotency_key = ? LIMIT 1;";
    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return false;
    sqlite3_bind_text(stmt, 1, key.c_str(), -1, SQLITE_STATIC);
    rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_ROW;
}

// ---------------------------------------------------------------------------
// findOrderIdByEngineId
// ---------------------------------------------------------------------------
std::optional<std::string> OrderService::findOrderIdByEngineId(db::Database& db,
                                                                int64_t engineOrderId) const {
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "SELECT order_id FROM orders WHERE engine_order_id = ? LIMIT 1;";
    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return std::nullopt;
    sqlite3_bind_int64(stmt, 1, engineOrderId);
    rc = sqlite3_step(stmt);
    if (rc != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        return std::nullopt;
    }
    const char* p = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
    std::string oid = p ? p : "";
    sqlite3_finalize(stmt);
    return oid.empty() ? std::nullopt : std::optional<std::string>(oid);
}

// ---------------------------------------------------------------------------
// getOrders
// ---------------------------------------------------------------------------
std::vector<OrderRecord> OrderService::getOrders(db::Database& db,
                                                  int64_t accountId,
                                                  const std::string& statusFilter) const {
    std::vector<OrderRecord> result;
    std::string sql =
        "SELECT order_id, account_id, symbol, side, order_type, status, "
        "requested_qty, filled_qty, remaining_qty, "
        "limit_price_paise, trigger_price_paise, avg_fill_price_paise, "
        "total_charges_paise, rejection_reason, cancellation_reason, "
        "submitted_at, updated_at, idempotency_key, COALESCE(engine_order_id, -1) "
        "FROM orders WHERE account_id = ?";
    if (!statusFilter.empty()) sql += " AND status = '" + statusFilter + "'";
    sql += " ORDER BY submitted_at DESC;";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.getHandle(), sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK)
        return result;
    sqlite3_bind_int64(stmt, 1, accountId);

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        OrderRecord r;
        auto text = [&](int col) -> std::string {
            const char* p = reinterpret_cast<const char*>(sqlite3_column_text(stmt, col));
            return p ? p : "";
        };
        r.order_id      = text(0);
        r.accountId     = sqlite3_column_int64(stmt, 1);
        r.symbol        = text(2);
        r.side          = text(3);
        r.orderType     = text(4);
        r.status        = text(5);
        r.requestedQty  = sqlite3_column_int(stmt, 6);
        r.filledQty     = sqlite3_column_int(stmt, 7);
        r.remainingQty  = sqlite3_column_int(stmt, 8);
        if (sqlite3_column_type(stmt, 9) != SQLITE_NULL)
            r.limitPricePaise = sqlite3_column_int64(stmt, 9);
        if (sqlite3_column_type(stmt, 10) != SQLITE_NULL)
            r.triggerPricePaise = sqlite3_column_int64(stmt, 10);
        if (sqlite3_column_type(stmt, 11) != SQLITE_NULL)
            r.avgFillPricePaise = sqlite3_column_int64(stmt, 11);
        r.totalChargesPaise  = sqlite3_column_int64(stmt, 12);
        r.rejectionReason    = text(13);
        r.cancellationReason = text(14);
        r.submittedAt        = sqlite3_column_int64(stmt, 15);
        r.updatedAt          = sqlite3_column_int64(stmt, 16);
        r.idempotencyKey     = text(17);
        r.engineOrderId      = sqlite3_column_int64(stmt, 18);
        result.push_back(std::move(r));
    }
    sqlite3_finalize(stmt);
    return result;
}

// ---------------------------------------------------------------------------
// getFills
// ---------------------------------------------------------------------------
std::vector<FillRecord> OrderService::getFills(db::Database& db,
                                               int64_t accountId,
                                               int limit,
                                               int offset) const {
    std::vector<FillRecord> result;
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT id, fill_id, order_id, account_id, symbol, side, quantity, "
        "price_paise, charges_paise, filled_at "
        "FROM fills WHERE account_id = ? "
        "ORDER BY filled_at DESC LIMIT ? OFFSET ?;";
    if (sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr) != SQLITE_OK)
        return result;
    sqlite3_bind_int64(stmt, 1, accountId);
    sqlite3_bind_int(stmt, 2, limit);
    sqlite3_bind_int(stmt, 3, offset);

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        FillRecord f;
        auto text = [&](int col) -> std::string {
            const char* p = reinterpret_cast<const char*>(sqlite3_column_text(stmt, col));
            return p ? p : "";
        };
        f.id          = sqlite3_column_int64(stmt, 0);
        f.fillId      = sqlite3_column_int64(stmt, 1);
        f.orderId     = text(2);
        f.accountId   = sqlite3_column_int64(stmt, 3);
        f.symbol      = text(4);
        f.side        = text(5);
        f.quantity    = sqlite3_column_int(stmt, 6);
        f.pricePaise  = sqlite3_column_int64(stmt, 7);
        f.chargesPaise= sqlite3_column_int64(stmt, 8);
        f.filledAt    = sqlite3_column_int64(stmt, 9);
        result.push_back(std::move(f));
    }
    sqlite3_finalize(stmt);
    return result;
}

// ---------------------------------------------------------------------------
// getOrder
// ---------------------------------------------------------------------------
std::optional<OrderRecord> OrderService::getOrder(db::Database& db,
                                                   int64_t accountId,
                                                   const std::string& orderId) const {
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT order_id, account_id, symbol, side, order_type, status, "
        "requested_qty, filled_qty, remaining_qty, "
        "limit_price_paise, trigger_price_paise, avg_fill_price_paise, "
        "total_charges_paise, rejection_reason, cancellation_reason, "
        "submitted_at, updated_at, idempotency_key, COALESCE(engine_order_id, -1) "
        "FROM orders WHERE account_id = ? AND order_id = ? LIMIT 1;";
    if (sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr) != SQLITE_OK)
        return std::nullopt;
    sqlite3_bind_int64(stmt, 1, accountId);
    sqlite3_bind_text(stmt, 2, orderId.c_str(), -1, SQLITE_STATIC);

    if (sqlite3_step(stmt) != SQLITE_ROW) {
        sqlite3_finalize(stmt);
        return std::nullopt;
    }

    OrderRecord r;
    auto text = [&](int col) -> std::string {
        const char* p = reinterpret_cast<const char*>(sqlite3_column_text(stmt, col));
        return p ? p : "";
    };
    r.order_id      = text(0);
    r.accountId     = sqlite3_column_int64(stmt, 1);
    r.symbol        = text(2);
    r.side          = text(3);
    r.orderType     = text(4);
    r.status        = text(5);
    r.requestedQty  = sqlite3_column_int(stmt, 6);
    r.filledQty     = sqlite3_column_int(stmt, 7);
    r.remainingQty  = sqlite3_column_int(stmt, 8);
    if (sqlite3_column_type(stmt, 9) != SQLITE_NULL)
        r.limitPricePaise = sqlite3_column_int64(stmt, 9);
    if (sqlite3_column_type(stmt, 10) != SQLITE_NULL)
        r.triggerPricePaise = sqlite3_column_int64(stmt, 10);
    if (sqlite3_column_type(stmt, 11) != SQLITE_NULL)
        r.avgFillPricePaise = sqlite3_column_int64(stmt, 11);
    r.totalChargesPaise  = sqlite3_column_int64(stmt, 12);
    r.rejectionReason    = text(13);
    r.cancellationReason = text(14);
    r.submittedAt        = sqlite3_column_int64(stmt, 15);
    r.updatedAt          = sqlite3_column_int64(stmt, 16);
    r.idempotencyKey     = text(17);
    r.engineOrderId      = sqlite3_column_int64(stmt, 18);
    sqlite3_finalize(stmt);

    return r;
}

} // namespace marketsim::services
