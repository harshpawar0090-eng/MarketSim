#pragma once
// backend/market_data/historical_candle_service.h
//
// Historical OHLCV candle retrieval and SQLite persistence service.
// Fetches genuine historical candles from Angel One SmartAPI when authenticated
// and caches/persists them in SQLite `historical_candles`. Never fabricates
// synthetic candles in LIVE mode.

#include "../db/database.h"
#include <cstdint>
#include <string>
#include <vector>

namespace marketsim::market_data {

struct CandleBar {
    int64_t timestamp{0}; // Unix epoch seconds (UTC)
    double open{0.0};
    double high{0.0};
    double low{0.0};
    double close{0.0};
    int64_t volume{0};
    std::string source;
};

struct TimeframeQuery {
    std::string timeframe;    // 1D, 1W, 1M, 3M, 6M, 1Y, MAX
    std::string interval;     // Angel One interval: FIVE_MINUTE, THIRTY_MINUTE, ONE_DAY, ONE_MINUTE, etc.
    int64_t fromEpoch{0};
    int64_t toEpoch{0};
    std::string fromDateStr;  // "YYYY-MM-DD HH:MM" IST
    std::string toDateStr;    // "YYYY-MM-DD HH:MM" IST
};

class HistoricalCandleService {
public:
    HistoricalCandleService() = default;

    /// Resolve a UI timeframe (1D, 1W, 1M, 3M, 6M, 1Y, MAX) and optional explicit interval.
    static TimeframeQuery resolveTimeframe(const std::string& timeframe,
                                           const std::string& explicitInterval = "",
                                           int64_t nowEpoch = 0);

    /// Upsert a single candle into SQLite `historical_candles`.
    static bool upsertCandle(db::Database& db,
                             const std::string& symbol,
                             const std::string& exchange,
                             const std::string& interval,
                             const CandleBar& bar,
                             const std::string& source);

    /// Upsert a batch of candles inside a single transaction.
    static int upsertCandles(db::Database& db,
                             const std::string& symbol,
                             const std::string& exchange,
                             const std::string& interval,
                             const std::vector<CandleBar>& bars,
                             const std::string& source);

    /// Query stored candles from SQLite ordered ascending by timestamp.
    static std::vector<CandleBar> getCandles(db::Database& db,
                                             const std::string& symbol,
                                             const std::string& exchange,
                                             const std::string& interval,
                                             int64_t fromEpoch,
                                             int64_t toEpoch,
                                             int limit = 2000);

    /// Parse Angel One SmartAPI getCandleData JSON payload into CandleBar vector.
    static std::vector<CandleBar> parseAngelOneCandleJson(const std::string& jsonBody,
                                                          std::string& outError);

    /// Fetch historical candles from Angel One SmartAPI REST endpoint.
    static std::vector<CandleBar> fetchFromAngelOne(const std::string& apiKey,
                                                    const std::string& jwtToken,
                                                    const std::string& exchange,
                                                    const std::string& exchangeToken,
                                                    const std::string& interval,
                                                    const std::string& fromDateStr,
                                                    const std::string& toDateStr,
                                                    std::string& outError);
};

} // namespace marketsim::market_data
