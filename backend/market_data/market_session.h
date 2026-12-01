#pragma once
// backend/market_data/market_session.h
//
// Market session state machine for the Indian National Stock Exchange (NSE).
// States:
//   - PRE_OPEN : 09:00 - 09:15 IST (order collection & equilibrium discovery)
//   - OPEN     : 09:15 - 15:30 IST (continuous normal trading)
//   - CLOSED   : 15:30 - 09:00 IST next trading day (post-close/after-market)
//   - HOLIDAY  : Weekends (Saturday, Sunday) and declared NSE holidays.

#include <string>
#include <ctime>
#include <cstdint>
#include <optional>
#include <vector>

namespace marketsim::market_data {

enum class MarketSessionState {
    PRE_OPEN,
    OPEN,
    CLOSED,
    HOLIDAY
};

std::string sessionStateToString(MarketSessionState state);
MarketSessionState sessionStateFromString(const std::string& str);

class MarketSessionManager {
public:
    MarketSessionManager();

    /// Returns session state for the given epoch timestamp (seconds UTC).
    /// If epochTimestamp == 0, uses the current system wall-clock time.
    MarketSessionState getSessionState(int64_t epochTimestamp = 0) const;

    /// True during continuous normal trading (OPEN: 09:15 - 15:30 IST).
    bool isContinuousTrading(int64_t epochTimestamp = 0) const;

    /// True if order entry is allowed (PRE_OPEN or OPEN).
    bool isTradingAllowed(int64_t epochTimestamp = 0) const;

    /// Returns the current IST time broken down as hour, minute, second.
    void getIstTime(int64_t epochTimestamp, int& year, int& month, int& day,
                    int& hour, int& minute, int& second, int& dayOfWeek) const;

    /// For deterministic testing: force a specific session state override.
    void setOverrideState(std::optional<MarketSessionState> overrideState);

    /// Checks if an official annual NSE holiday calendar is configured for the given year.
    bool isHolidayCalendarConfigured(int year) const;

    /// Checks if a given year-month-day (IST) is an official NSE market holiday.
    /// Returns false for years whose official calendar is not yet configured.
    bool isNseHoliday(int year, int month, int day) const;

private:
    std::optional<MarketSessionState> overrideState_;
};

} // namespace marketsim::market_data
