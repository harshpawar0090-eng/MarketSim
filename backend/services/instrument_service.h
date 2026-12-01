#pragma once
// backend/services/instrument_service.h
// Ensures market symbols are registered in the instruments table.

#include "../db/database.h"
#include <string>

namespace marketsim::services {

class InstrumentService {
public:
    /// Inserts the symbol if it does not already exist.
    /// sector and display_name may be empty.
    void ensureInstrument(db::Database& db,
                          const std::string& symbol,
                          const std::string& displayName = "",
                          const std::string& sector = "",
                          const std::string& exchange = "NSE");
};

} // namespace marketsim::services
