// backend/services/engine_restoration.cpp
//
// Restores open orders (LIMIT and STOP) from DB into the execution engine on startup.

#include "engine_restoration.h"
#include "../vendor/sqlite/sqlite3.h"

#include <iostream>
#include <string>

namespace marketsim::services {

static execution::OrderSide parseSide(const std::string& s) {
    return (s == "BUY") ? execution::OrderSide::Buy : execution::OrderSide::Sell;
}

static execution::OrderType parseType(const std::string& s) {
    if (s == "LIMIT")       return execution::OrderType::Limit;
    if (s == "STOP")        return execution::OrderType::Stop;
    if (s == "STOP_LOSS")   return execution::OrderType::StopLoss;
    if (s == "TAKE_PROFIT") return execution::OrderType::TakeProfit;
    if (s == "STOP_LIMIT")  return execution::OrderType::StopLimit;
    return execution::OrderType::Market;
}

int EngineRestoration::restoreOrders(db::Database& db,
                                      int64_t accountId,
                                      execution::ExecutionService& engine) {
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT order_id, symbol, side, order_type, status, "
        "requested_qty, filled_qty, remaining_qty, "
        "limit_price_paise, trigger_price_paise "
        "FROM orders "
        "WHERE account_id = ? AND status IN ('ACCEPTED','PARTIAL','PENDING') "
        "ORDER BY submitted_at ASC;";

    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) {
        std::cerr << "[EngineRestoration] Failed to prepare query: "
                  << sqlite3_errmsg(db.getHandle()) << "\n";
        return 0;
    }
    sqlite3_bind_int64(stmt, 1, accountId);

    int restored = 0;

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        auto text = [&](int col) -> std::string {
            const char* p = reinterpret_cast<const char*>(sqlite3_column_text(stmt, col));
            return p ? p : "";
        };

        std::string orderIdStr = text(0);
        std::string symbol     = text(1);
        std::string sideStr    = text(2);
        std::string typeStr    = text(3);
        std::string statusStr  = text(4);
        int remainingQty       = sqlite3_column_int(stmt, 7);
        double limitPrice      = (sqlite3_column_type(stmt, 8) != SQLITE_NULL)
                                 ? sqlite3_column_int64(stmt, 8) / 100.0 : 0.0;
        double triggerPrice    = (sqlite3_column_type(stmt, 9) != SQLITE_NULL)
                                 ? sqlite3_column_int64(stmt, 9) / 100.0 : 0.0;

        if (remainingQty <= 0) continue;

        execution::OrderId oid = 0;
        try {
            oid = std::stoull(orderIdStr);
        } catch (...) {
            std::cerr << "[EngineRestoration] Invalid order_id: " << orderIdStr << "\n";
            continue;
        }

        execution::OrderSide side = parseSide(sideStr);
        execution::OrderType type = parseType(typeStr);

        if (execution::Order::isStopType(type) || statusStr == "PENDING") {
            try {
                engine.restoreStopOrder(oid, type, side, symbol, remainingQty, triggerPrice, limitPrice);
                std::cout << "[EngineRestoration] Restored STOP " << sideStr
                          << " " << symbol << " id=" << oid
                          << " qty=" << remainingQty
                          << " trigger=" << triggerPrice << "\n";
                ++restored;
            } catch (const std::exception& ex) {
                std::cerr << "[EngineRestoration] Could not restore stop order " << oid
                          << ": " << ex.what() << "\n";
            }
        } else if (type == execution::OrderType::Limit && limitPrice > 0.0) {
            try {
                auto receipt = engine.restoreLimitOrder(oid, side, symbol, remainingQty, limitPrice);
                std::cout << "[EngineRestoration] Restored LIMIT " << sideStr
                          << " " << symbol << " id=" << oid
                          << " qty=" << remainingQty
                          << " @ " << limitPrice << "\n";
                ++restored;
                (void)receipt;
            } catch (const std::exception& ex) {
                std::cerr << "[EngineRestoration] Could not restore limit order " << oid
                          << ": " << ex.what() << "\n";
            }
        } else {
            std::cout << "[EngineRestoration] Skipping unhandled resting order "
                      << symbol << " id=" << oid << " type=" << typeStr << "\n";
        }
    }
    sqlite3_finalize(stmt);

    if (restored > 0)
        std::cout << "[EngineRestoration] Restored " << restored << " open order(s).\n";

    return restored;
}

} // namespace marketsim::services
