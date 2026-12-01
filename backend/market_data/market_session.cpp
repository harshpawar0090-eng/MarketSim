// backend/market_data/market_session.cpp

#include "market_session.h"
#include <chrono>

namespace marketsim::market_data {

std::string sessionStateToString(MarketSessionState state) {
    switch (state) {
        case MarketSessionState::PRE_OPEN: return "PRE_OPEN";
        case MarketSessionState::OPEN:     return "OPEN";
        case MarketSessionState::CLOSED:   return "CLOSED";
        case MarketSessionState::HOLIDAY:  return "HOLIDAY";
        default:                           return "UNKNOWN";
    }
}

MarketSessionState sessionStateFromString(const std::string& str) {
    if (str == "PRE_OPEN") return MarketSessionState::PRE_OPEN;
    if (str == "OPEN")     return MarketSessionState::OPEN;
    if (str == "CLOSED")   return MarketSessionState::CLOSED;
    if (str == "HOLIDAY")  return MarketSessionState::HOLIDAY;
    return MarketSessionState::CLOSED;
}

MarketSessionManager::MarketSessionManager() = default;

void MarketSessionManager::setOverrideState(std::optional<MarketSessionState> overrideState) {
    overrideState_ = overrideState;
}

void MarketSessionManager::getIstTime(int64_t epochTimestamp, int& year, int& month, int& day,
                                      int& hour, int& minute, int& second, int& dayOfWeek) const {
    if (epochTimestamp == 0) {
        epochTimestamp = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
    }

    // IST is UTC + 5 hours 30 minutes (+19800 seconds)
    std::time_t istTime = static_cast<std::time_t>(epochTimestamp + 19800);
    std::tm tmVal{};

#if defined(_WIN32)
    gmtime_s(&tmVal, &istTime);
#else
    gmtime_r(&istTime, &tmVal);
#endif

    year = tmVal.tm_year + 1900;
    month = tmVal.tm_mon + 1;
    day = tmVal.tm_mday;
    hour = tmVal.tm_hour;
    minute = tmVal.tm_min;
    second = tmVal.tm_sec;
    dayOfWeek = tmVal.tm_wday; // 0 = Sunday, 6 = Saturday
}

bool MarketSessionManager::isHolidayCalendarConfigured(int year) const {
    return year == 2026;
}

bool MarketSessionManager::isNseHoliday(int year, int month, int day) const {
    // Only evaluate against explicit, officially configured annual NSE calendars.
    // Unconfigured years return false rather than relying on an incomplete fixed-date fallback.
    if (!isHolidayCalendarConfigured(year)) {
        return false;
    }

    // Official NSE Capital Market (Equity Segment) weekday trading holidays for 2026
    // Source: NSE 2026 holiday circular + NSE/CMTR/72260 (Jan 12, 2026)
    if (year == 2026) {
        struct HolidayDate { int month; int day; };
        static constexpr HolidayDate kNseHolidays2026[] = {
            { 1, 15}, // Maharashtra Municipal Corporation Elections (Thu, NSE/CMTR/72260)
            { 1, 26}, // Republic Day (Mon)
            { 3,  3}, // Holi (Tue)
            { 3, 26}, // Shri Ram Navami (Thu)
            { 3, 31}, // Shri Mahavir Jayanti (Tue)
            { 4,  3}, // Good Friday (Fri)
            { 4, 14}, // Dr. Baba Saheb Ambedkar Jayanti (Tue)
            { 5,  1}, // Maharashtra Day (Fri)
            { 5, 28}, // Bakri Id (Thu)
            { 6, 26}, // Muharram (Fri)
            { 9, 14}, // Ganesh Chaturthi (Mon)
            {10,  2}, // Mahatma Gandhi Jayanti (Fri)
            {10, 20}, // Dussehra (Tue)
            {11, 10}, // Diwali-Balipratipada (Tue)
            {11, 24}, // Prakash Gurpurb Sri Guru Nanak Dev (Tue)
            {12, 25}, // Christmas (Fri)
        };
        for (const auto& h : kNseHolidays2026) {
            if (h.month == month && h.day == day) return true;
        }
        return false;
    }

    return false;
}

MarketSessionState MarketSessionManager::getSessionState(int64_t epochTimestamp) const {
    if (overrideState_.has_value()) {
        return *overrideState_;
    }

    int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0, dayOfWeek = 0;
    getIstTime(epochTimestamp, year, month, day, hour, minute, second, dayOfWeek);

    // Weekends are holidays (0 = Sunday, 6 = Saturday)
    if (dayOfWeek == 0 || dayOfWeek == 6) {
        return MarketSessionState::HOLIDAY;
    }

    // Declared calendar holidays
    if (isNseHoliday(year, month, day)) {
        return MarketSessionState::HOLIDAY;
    }

    int minuteOfDay = hour * 60 + minute;

    // 09:00 - 09:15 IST : Pre-open session
    if (minuteOfDay >= 540 && minuteOfDay < 555) {
        return MarketSessionState::PRE_OPEN;
    }

    // 09:15 - 15:30 IST : Continuous trading session
    if (minuteOfDay >= 555 && minuteOfDay < 930) {
        return MarketSessionState::OPEN;
    }

    // Before 09:00 or after 15:30 : Closed
    return MarketSessionState::CLOSED;
}

bool MarketSessionManager::isContinuousTrading(int64_t epochTimestamp) const {
    return getSessionState(epochTimestamp) == MarketSessionState::OPEN;
}

bool MarketSessionManager::isTradingAllowed(int64_t epochTimestamp) const {
    MarketSessionState st = getSessionState(epochTimestamp);
    return st == MarketSessionState::OPEN || st == MarketSessionState::PRE_OPEN;
}

} // namespace marketsim::market_data
