// backend/services/instrument_service.cpp

#include "instrument_service.h"
#include "../vendor/sqlite/sqlite3.h"

#include <ctime>

namespace marketsim::services {

void InstrumentService::ensureInstrument(db::Database& db,
                                         const std::string& symbol,
                                         const std::string& displayName,
                                         const std::string& sector,
                                         const std::string& exchange) {
    int64_t now = static_cast<int64_t>(std::time(nullptr));
    sqlite3_stmt* stmt = nullptr;
    const char* sql =
        "INSERT OR IGNORE INTO instruments(symbol, display_name, sector, exchange, created_at) "
        "VALUES(?, ?, ?, ?, ?);";
    int rc = sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr);
    if (rc != SQLITE_OK) return;

    sqlite3_bind_text(stmt, 1, symbol.c_str(), -1, SQLITE_STATIC);
    if (!displayName.empty())
        sqlite3_bind_text(stmt, 2, displayName.c_str(), -1, SQLITE_STATIC);
    else
        sqlite3_bind_null(stmt, 2);
    if (!sector.empty())
        sqlite3_bind_text(stmt, 3, sector.c_str(), -1, SQLITE_STATIC);
    else
        sqlite3_bind_null(stmt, 3);
    sqlite3_bind_text(stmt, 4, exchange.c_str(), -1, SQLITE_STATIC);
    sqlite3_bind_int64(stmt, 5, now);

    sqlite3_step(stmt);
    sqlite3_finalize(stmt);
}

} // namespace marketsim::services
