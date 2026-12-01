// backend/services/portfolio_service.cpp

#include "portfolio_service.h"
#include "../db/transaction.h"
#include "../vendor/sqlite/sqlite3.h"

#include <cmath>
#include <ctime>
#include <stdexcept>

namespace marketsim::services {

void PortfolioService::applyFill(db::Database& db,
                                 int64_t accountId,
                                 const std::string& symbol,
                                 int quantity,
                                 int64_t pricePaise,
                                 bool isBuy) {
    int64_t now = static_cast<int64_t>(std::time(nullptr));

    // Read existing long position
    int longQty = 0;
    int64_t longAvgPaise = 0;
    int64_t longRealisedPnl = 0;
    {
        sqlite3_stmt* stmt = nullptr;
        const char* sql = "SELECT quantity, avg_price_paise, realised_pnl_paise "
                          "FROM positions WHERE account_id = ? AND symbol = ? AND is_short = 0;";
        if (sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_int64(stmt, 1, accountId);
            sqlite3_bind_text(stmt, 2, symbol.c_str(), -1, SQLITE_STATIC);
            if (sqlite3_step(stmt) == SQLITE_ROW) {
                longQty = sqlite3_column_int(stmt, 0);
                longAvgPaise = sqlite3_column_int64(stmt, 1);
                longRealisedPnl = sqlite3_column_int64(stmt, 2);
            }
            sqlite3_finalize(stmt);
        }
    }

    // Read existing short position
    int shortQty = 0;
    int64_t shortAvgPaise = 0;
    int64_t shortRealisedPnl = 0;
    {
        sqlite3_stmt* stmt = nullptr;
        const char* sql = "SELECT quantity, avg_price_paise, realised_pnl_paise "
                          "FROM positions WHERE account_id = ? AND symbol = ? AND is_short = 1;";
        if (sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_int64(stmt, 1, accountId);
            sqlite3_bind_text(stmt, 2, symbol.c_str(), -1, SQLITE_STATIC);
            if (sqlite3_step(stmt) == SQLITE_ROW) {
                shortQty = sqlite3_column_int(stmt, 0);
                shortAvgPaise = sqlite3_column_int64(stmt, 1);
                shortRealisedPnl = sqlite3_column_int64(stmt, 2);
            }
            sqlite3_finalize(stmt);
        }
    }

    int remainingQty = quantity;

    if (isBuy) {
        // BUY: covers short first, then remainder opens/adds to long
        if (shortQty > 0) {
            int coverQty = std::min(shortQty, remainingQty);
            // short P&L: (shortAvgPrice - currentPrice) * coverQty
            int64_t pnl = (shortAvgPaise - pricePaise) * coverQty;
            shortRealisedPnl += pnl;
            shortQty -= coverQty;
            remainingQty -= coverQty;
            if (shortQty == 0) {
                shortAvgPaise = 0;
            }
        }

        if (remainingQty > 0) {
            int newTotal = longQty + remainingQty;
            int64_t newAvg = (longQty * longAvgPaise + remainingQty * pricePaise) / newTotal;
            longQty = newTotal;
            longAvgPaise = newAvg;
        }
    } else {
        // SELL: closes long first, then remainder opens/adds to short
        if (longQty > 0) {
            int closeQty = std::min(longQty, remainingQty);
            // long P&L: (currentPrice - longAvgPrice) * closeQty
            int64_t pnl = (pricePaise - longAvgPaise) * closeQty;
            longRealisedPnl += pnl;
            longQty -= closeQty;
            remainingQty -= closeQty;
            if (longQty == 0) {
                longAvgPaise = 0;
            }
        }

        if (remainingQty > 0) {
            int newTotal = shortQty + remainingQty;
            int64_t newAvg = (shortQty * shortAvgPaise + remainingQty * pricePaise) / newTotal;
            shortQty = newTotal;
            shortAvgPaise = newAvg;
        }
    }

    // Upsert long row
    {
        sqlite3_stmt* stmt = nullptr;
        const char* sql =
            "INSERT INTO positions(account_id, symbol, quantity, avg_price_paise, is_short, realised_pnl_paise, created_at, updated_at) "
            "VALUES(?, ?, ?, ?, 0, ?, ?, ?) "
            "ON CONFLICT(account_id, symbol, is_short) DO UPDATE SET "
            "quantity = excluded.quantity, avg_price_paise = excluded.avg_price_paise, "
            "realised_pnl_paise = excluded.realised_pnl_paise, updated_at = excluded.updated_at;";
        if (sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_int64(stmt, 1, accountId);
            sqlite3_bind_text(stmt, 2, symbol.c_str(), -1, SQLITE_STATIC);
            sqlite3_bind_int(stmt, 3, longQty);
            sqlite3_bind_int64(stmt, 4, longAvgPaise);
            sqlite3_bind_int64(stmt, 5, longRealisedPnl);
            sqlite3_bind_int64(stmt, 6, now);
            sqlite3_bind_int64(stmt, 7, now);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    }

    // Upsert short row
    {
        sqlite3_stmt* stmt = nullptr;
        const char* sql =
            "INSERT INTO positions(account_id, symbol, quantity, avg_price_paise, is_short, realised_pnl_paise, created_at, updated_at) "
            "VALUES(?, ?, ?, ?, 1, ?, ?, ?) "
            "ON CONFLICT(account_id, symbol, is_short) DO UPDATE SET "
            "quantity = excluded.quantity, avg_price_paise = excluded.avg_price_paise, "
            "realised_pnl_paise = excluded.realised_pnl_paise, updated_at = excluded.updated_at;";
        if (sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_int64(stmt, 1, accountId);
            sqlite3_bind_text(stmt, 2, symbol.c_str(), -1, SQLITE_STATIC);
            sqlite3_bind_int(stmt, 3, shortQty);
            sqlite3_bind_int64(stmt, 4, shortAvgPaise);
            sqlite3_bind_int64(stmt, 5, shortRealisedPnl);
            sqlite3_bind_int64(stmt, 6, now);
            sqlite3_bind_int64(stmt, 7, now);
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    }
}

void PortfolioService::restorePortfolio(db::Database& db,
                                        int64_t accountId,
                                        portfolio::Portfolio& port) {
    // Read all fills in chronological order
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT symbol, side, quantity, price_paise "
        "FROM fills WHERE account_id = ? "
        "ORDER BY id ASC;";
    if (sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr) != SQLITE_OK)
        return;

    sqlite3_bind_int64(stmt, 1, accountId);

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        const char* sym = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
        std::string symbol = sym ? sym : "";
        const char* sd = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
        std::string side = sd ? sd : "";
        int qty = sqlite3_column_int(stmt, 2);
        int64_t pricePaise = sqlite3_column_int64(stmt, 3);
        double price = static_cast<double>(pricePaise) / 100.0;

        if (side == "BUY") {
            port.applyBuyFill(symbol, qty, price);
        } else {
            port.applySellFill(symbol, qty, price);
        }
    }
    sqlite3_finalize(stmt);
}

std::vector<PositionRecord> PortfolioService::getPositions(db::Database& db,
                                                           int64_t accountId) const {
    std::vector<PositionRecord> result;
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "SELECT id, account_id, symbol, quantity, avg_price_paise, is_short, realised_pnl_paise, updated_at "
        "FROM positions WHERE account_id = ? AND quantity > 0 "
        "ORDER BY symbol ASC, is_short ASC;";
    if (sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr) != SQLITE_OK)
        return result;

    sqlite3_bind_int64(stmt, 1, accountId);

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        PositionRecord r;
        r.id = sqlite3_column_int64(stmt, 0);
        r.accountId = sqlite3_column_int64(stmt, 1);
        const char* sym = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 2));
        r.symbol = sym ? sym : "";
        r.quantity = sqlite3_column_int(stmt, 3);
        r.avgPricePaise = sqlite3_column_int64(stmt, 4);
        r.isShort = (sqlite3_column_int(stmt, 5) != 0);
        r.realisedPnlPaise = sqlite3_column_int64(stmt, 6);
        r.updatedAt = sqlite3_column_int64(stmt, 7);
        result.push_back(std::move(r));
    }
    sqlite3_finalize(stmt);
    return result;
}

} // namespace marketsim::services
