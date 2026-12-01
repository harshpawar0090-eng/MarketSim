#pragma once
// backend/market_data/nse_instrument_service.h
//
// Manages NSE instrument master and Angel One exchange-token mappings in SQLite.

#include "../db/database.h"
#include <string>
#include <vector>
#include <optional>

namespace marketsim::market_data {

struct NseInstrumentRecord {
    std::string symbol;
    std::string exchange{"NSE"};
    std::string exchangeToken;
    std::string instrumentName;
    std::string series{"EQ"};
    std::string instrumentType{"EQUITY"};
    int lotSize{1};
    int tickSizePaise{5};
    std::string isin;
    std::string sector;
    bool isActive{true};
    int64_t createdAt{0};
    int64_t updatedAt{0};

    /// Returns true if this record represents a genuine exchange-listed
    /// instrument (stock or index) rather than a backward-compat SIM mapping.
    bool isGenuineExchangeInstrument() const {
        return isActive && !exchangeToken.empty() && isin.rfind("SIM", 0) != 0;
    }
};

class NseInstrumentService {
public:
    explicit NseInstrumentService(db::Database* db = nullptr) : db_(db) {}

    void setDatabase(db::Database* db) { db_ = db; }
    db::Database* getDatabase() const { return db_; }

    /// Registers or updates an NSE instrument mapping.
    bool upsertInstrument(db::Database& db, const NseInstrumentRecord& rec);
    bool upsertInstrument(const NseInstrumentRecord& rec) {
        if (db_) return upsertInstrument(*db_, rec);
        return false;
    }

    /// Looks up symbol by exchange token. Returns empty optional if not found.
    std::optional<NseInstrumentRecord> findByToken(db::Database& db,
                                                  const std::string& exchange,
                                                  const std::string& token) const;
    std::optional<NseInstrumentRecord> findByToken(const std::string& exchange,
                                                  const std::string& token) const {
        if (db_) return findByToken(*db_, exchange, token);
        return std::nullopt;
    }

    std::optional<NseInstrumentRecord> findByExchangeToken(db::Database& db,
                                                          const std::string& exchange,
                                                          const std::string& token) const {
        return findByToken(db, exchange, token);
    }
    std::optional<NseInstrumentRecord> findByExchangeToken(const std::string& exchange,
                                                          const std::string& token) const {
        return findByToken(exchange, token);
    }

    /// Looks up instrument record by symbol.
    std::optional<NseInstrumentRecord> findBySymbol(db::Database& db,
                                                   const std::string& symbol) const;
    std::optional<NseInstrumentRecord> findBySymbol(const std::string& symbol) const {
        if (db_) return findBySymbol(*db_, symbol);
        return std::nullopt;
    }

    /// Lists all active tradable instruments.
    std::vector<NseInstrumentRecord> listAll(db::Database& db) const;
    std::vector<NseInstrumentRecord> listAll() const {
        if (db_) return listAll(*db_);
        return {};
    }
    std::vector<NseInstrumentRecord> getAllActive() const {
        return listAll();
    }

    /// Count of total instruments registered in nse_instruments.
    int count(db::Database& db) const;
    int count() const {
        if (db_) return count(*db_);
        return 0;
    }

private:
    db::Database* db_{nullptr};
};

} // namespace marketsim::market_data
