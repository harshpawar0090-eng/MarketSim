// backend/market_data/nse_instrument_service.cpp

#include "nse_instrument_service.h"
#include "../vendor/sqlite/sqlite3.h"
#include <ctime>

namespace marketsim::market_data {

bool NseInstrumentService::upsertInstrument(db::Database& db, const NseInstrumentRecord& rec) {
    int64_t now = static_cast<int64_t>(std::time(nullptr));
    const char* sql =
        "INSERT INTO nse_instruments("
        "  symbol, exchange, exchange_token, instrument_name, lot_size, tick_size_paise, isin, sector, is_active, created_at, updated_at"
        ") VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(symbol) DO UPDATE SET "
        "  exchange = excluded.exchange, "
        "  exchange_token = excluded.exchange_token, "
        "  instrument_name = excluded.instrument_name, "
        "  lot_size = excluded.lot_size, "
        "  tick_size_paise = excluded.tick_size_paise, "
        "  isin = excluded.isin, "
        "  sector = excluded.sector, "
        "  is_active = excluded.is_active, "
        "  updated_at = excluded.updated_at;";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    sqlite3_bind_text(stmt, 1, rec.symbol.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, rec.exchange.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 3, rec.exchangeToken.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 4, rec.instrumentName.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 5, rec.lotSize);
    sqlite3_bind_int(stmt, 6, rec.tickSizePaise);
    sqlite3_bind_text(stmt, 7, rec.isin.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 8, rec.sector.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 9, rec.isActive ? 1 : 0);
    sqlite3_bind_int64(stmt, 10, rec.createdAt > 0 ? rec.createdAt : now);
    sqlite3_bind_int64(stmt, 11, now);

    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

static NseInstrumentRecord rowToRecord(sqlite3_stmt* stmt) {
    NseInstrumentRecord r;
    auto text = [&](int col) -> std::string {
        const char* p = reinterpret_cast<const char*>(sqlite3_column_text(stmt, col));
        return p ? p : "";
    };
    r.symbol         = text(0);
    r.exchange       = text(1);
    r.exchangeToken  = text(2);
    r.instrumentName = text(3);
    r.lotSize        = sqlite3_column_int(stmt, 4);
    r.tickSizePaise  = sqlite3_column_int(stmt, 5);
    r.isin           = text(6);
    r.sector         = text(7);
    r.isActive       = sqlite3_column_int(stmt, 8) != 0;
    r.createdAt      = sqlite3_column_int64(stmt, 9);
    r.updatedAt      = sqlite3_column_int64(stmt, 10);
    return r;
}

std::optional<NseInstrumentRecord> NseInstrumentService::findByToken(db::Database& db,
                                                                     const std::string& exchange,
                                                                     const std::string& token) const {
    const char* sql =
        "SELECT symbol, exchange, exchange_token, instrument_name, lot_size, tick_size_paise, isin, sector, is_active, created_at, updated_at "
        "FROM nse_instruments WHERE exchange = ? AND exchange_token = ? LIMIT 1;";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return std::nullopt;
    }

    sqlite3_bind_text(stmt, 1, exchange.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, token.c_str(), -1, SQLITE_STATIC);

    std::optional<NseInstrumentRecord> result;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        result = rowToRecord(stmt);
    }
    sqlite3_finalize(stmt);
    return result;
}

std::optional<NseInstrumentRecord> NseInstrumentService::findBySymbol(db::Database& db,
                                                                      const std::string& symbol) const {
    const char* sql =
        "SELECT symbol, exchange, exchange_token, instrument_name, lot_size, tick_size_paise, isin, sector, is_active, created_at, updated_at "
        "FROM nse_instruments WHERE symbol = ? LIMIT 1;";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return std::nullopt;
    }

    sqlite3_bind_text(stmt, 1, symbol.c_str(), -1, SQLITE_STATIC);

    std::optional<NseInstrumentRecord> result;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        result = rowToRecord(stmt);
    }
    sqlite3_finalize(stmt);
    return result;
}

std::vector<NseInstrumentRecord> NseInstrumentService::listAll(db::Database& db) const {
    std::vector<NseInstrumentRecord> list;
    const char* sql =
        "SELECT symbol, exchange, exchange_token, instrument_name, lot_size, tick_size_paise, isin, sector, is_active, created_at, updated_at "
        "FROM nse_instruments WHERE is_active = 1 ORDER BY symbol ASC;";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return list;
    }

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        list.push_back(rowToRecord(stmt));
    }
    sqlite3_finalize(stmt);
    return list;
}

int NseInstrumentService::count(db::Database& db) const {
    return db.queryScalarInt("SELECT COUNT(*) FROM nse_instruments WHERE is_active = 1;", 0);
}

} // namespace marketsim::market_data
