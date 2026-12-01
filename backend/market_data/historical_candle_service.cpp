// backend/market_data/historical_candle_service.cpp
#include "historical_candle_service.h"
#include "angelone_live_connection.h"
#include "../db/transaction.h"
#include "../vendor/sqlite/sqlite3.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <iomanip>
#include <sstream>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>

namespace marketsim::market_data {

static std::wstring toWideStr(const std::string& str) {
    if (str.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), nullptr, 0);
    std::wstring out(len, 0);
    MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), &out[0], len);
    return out;
}

static std::string formatIstDateTime(int64_t utcEpoch) {
    // IST = UTC + 19800s (5h 30m)
    std::time_t istTime = static_cast<std::time_t>(utcEpoch + 19800);
    std::tm tmVal{};
#if defined(_WIN32)
    gmtime_s(&tmVal, &istTime);
#else
    gmtime_r(&istTime, &tmVal);
#endif
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", &tmVal);
    return std::string(buf);
}

static int64_t parseIso8601ToUtcEpoch(const std::string& ts) {
    // Expected formats: "2026-11-30T09:15:00+05:30" or "2026-11-30 09:15:00"
    int year = 0, mon = 0, day = 0, hour = 0, min = 0, sec = 0;
    if (std::sscanf(ts.c_str(), "%d-%d-%dT%d:%d:%d", &year, &mon, &day, &hour, &min, &sec) < 5) {
        if (std::sscanf(ts.c_str(), "%d-%d-%d %d:%d:%d", &year, &mon, &day, &hour, &min, &sec) < 3) {
            return 0;
        }
    }
    std::tm tmVal{};
    tmVal.tm_year = year - 1900;
    tmVal.tm_mon = mon - 1;
    tmVal.tm_mday = day;
    tmVal.tm_hour = hour;
    tmVal.tm_min = min;
    tmVal.tm_sec = sec;
#if defined(_WIN32)
    int64_t localAsUtc = static_cast<int64_t>(_mkgmtime(&tmVal));
#else
    int64_t localAsUtc = static_cast<int64_t>(timegm(&tmVal));
#endif
    // Check timezone offset like +05:30 or -05:00
    size_t tzPos = ts.find_first_of("+-", 10);
    if (tzPos != std::string::npos && tzPos + 5 <= ts.size()) {
        char sign = ts[tzPos];
        int tzH = 0, tzM = 0;
        if (std::sscanf(ts.c_str() + tzPos + 1, "%d:%d", &tzH, &tzM) >= 1) {
            int64_t offsetSec = static_cast<int64_t>(tzH) * 3600 + static_cast<int64_t>(tzM) * 60;
            return (sign == '+') ? (localAsUtc - offsetSec) : (localAsUtc + offsetSec);
        }
    }
    // Default to IST (+05:30) if no explicit offset
    return localAsUtc - 19800;
}

TimeframeQuery HistoricalCandleService::resolveTimeframe(const std::string& timeframe,
                                                         const std::string& explicitInterval,
                                                         int64_t nowEpoch) {
    if (nowEpoch <= 0) {
        nowEpoch = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
    }

    TimeframeQuery q;
    q.timeframe = timeframe.empty() ? "3M" : timeframe;
    q.toEpoch = nowEpoch;

    int64_t lookbackSec = 90LL * 86400LL;
    std::string defaultInterval = "ONE_DAY";

    if (q.timeframe == "1D") {
        lookbackSec = 3LL * 86400LL; // covers weekend/holiday to ensure latest trading day is included
        defaultInterval = "FIVE_MINUTE";
    } else if (q.timeframe == "1W") {
        lookbackSec = 7LL * 86400LL;
        defaultInterval = "THIRTY_MINUTE";
    } else if (q.timeframe == "1M") {
        lookbackSec = 30LL * 86400LL;
        defaultInterval = "ONE_DAY";
    } else if (q.timeframe == "3M") {
        lookbackSec = 90LL * 86400LL;
        defaultInterval = "ONE_DAY";
    } else if (q.timeframe == "6M") {
        lookbackSec = 180LL * 86400LL;
        defaultInterval = "ONE_DAY";
    } else if (q.timeframe == "1Y") {
        lookbackSec = 365LL * 86400LL;
        defaultInterval = "ONE_DAY";
    } else if (q.timeframe == "MAX") {
        lookbackSec = 5LL * 365LL * 86400LL;
        defaultInterval = "ONE_DAY";
    }

    q.interval = explicitInterval.empty() ? defaultInterval : explicitInterval;
    q.fromEpoch = (nowEpoch > lookbackSec) ? (nowEpoch - lookbackSec) : 0;
    q.fromDateStr = formatIstDateTime(q.fromEpoch);
    q.toDateStr = formatIstDateTime(q.toEpoch);
    return q;
}

bool HistoricalCandleService::upsertCandle(db::Database& db,
                                           const std::string& symbol,
                                           const std::string& exchange,
                                           const std::string& interval,
                                           const CandleBar& bar,
                                           const std::string& source) {
    if (!db.isOpen() || symbol.empty() || interval.empty() || bar.timestamp <= 0) {
        return false;
    }
    const char* sql =
        "INSERT INTO historical_candles("
        "  symbol, exchange, interval, timestamp, open_paise, high_paise, low_paise, close_paise, volume, source, updated_at"
        ") VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(symbol, exchange, interval, timestamp) DO UPDATE SET "
        "  open_paise = excluded.open_paise, "
        "  high_paise = excluded.high_paise, "
        "  low_paise = excluded.low_paise, "
        "  close_paise = excluded.close_paise, "
        "  volume = excluded.volume, "
        "  source = excluded.source, "
        "  updated_at = excluded.updated_at;";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    int64_t now = static_cast<int64_t>(std::time(nullptr));
    sqlite3_bind_text(stmt, 1, symbol.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, exchange.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, interval.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 4, bar.timestamp);
    sqlite3_bind_int64(stmt, 5, static_cast<int64_t>(std::llround(bar.open * 100.0)));
    sqlite3_bind_int64(stmt, 6, static_cast<int64_t>(std::llround(bar.high * 100.0)));
    sqlite3_bind_int64(stmt, 7, static_cast<int64_t>(std::llround(bar.low * 100.0)));
    sqlite3_bind_int64(stmt, 8, static_cast<int64_t>(std::llround(bar.close * 100.0)));
    sqlite3_bind_int64(stmt, 9, bar.volume);
    sqlite3_bind_text(stmt, 10, source.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 11, now);

    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE;
}

int HistoricalCandleService::upsertCandles(db::Database& db,
                                           const std::string& symbol,
                                           const std::string& exchange,
                                           const std::string& interval,
                                           const std::vector<CandleBar>& bars,
                                           const std::string& source) {
    if (!db.isOpen() || bars.empty()) return 0;
    db::Transaction txn(db);
    int count = 0;
    for (const auto& bar : bars) {
        if (upsertCandle(db, symbol, exchange, interval, bar, source)) {
            count++;
        }
    }
    txn.commit();
    return count;
}

std::vector<CandleBar> HistoricalCandleService::getCandles(db::Database& db,
                                                           const std::string& symbol,
                                                           const std::string& exchange,
                                                           const std::string& interval,
                                                           int64_t fromEpoch,
                                                           int64_t toEpoch,
                                                           int limit) {
    std::vector<CandleBar> result;
    if (!db.isOpen() || symbol.empty() || interval.empty()) return result;

    const char* sql =
        "SELECT timestamp, open_paise, high_paise, low_paise, close_paise, volume, source "
        "FROM historical_candles "
        "WHERE symbol = ? AND exchange = ? AND interval = ? AND timestamp >= ? AND timestamp <= ? "
        "ORDER BY timestamp ASC "
        "LIMIT ?;";

    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db.getHandle(), sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return result;
    }

    sqlite3_bind_text(stmt, 1, symbol.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, exchange.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 3, interval.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 4, fromEpoch);
    sqlite3_bind_int64(stmt, 5, toEpoch);
    sqlite3_bind_int(stmt, 6, limit);

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        CandleBar b;
        b.timestamp = sqlite3_column_int64(stmt, 0);
        b.open   = static_cast<double>(sqlite3_column_int64(stmt, 1)) / 100.0;
        b.high   = static_cast<double>(sqlite3_column_int64(stmt, 2)) / 100.0;
        b.low    = static_cast<double>(sqlite3_column_int64(stmt, 3)) / 100.0;
        b.close  = static_cast<double>(sqlite3_column_int64(stmt, 4)) / 100.0;
        b.volume = sqlite3_column_int64(stmt, 5);
        const unsigned char* srcPtr = sqlite3_column_text(stmt, 6);
        b.source = srcPtr ? reinterpret_cast<const char*>(srcPtr) : "";
        result.push_back(std::move(b));
    }
    sqlite3_finalize(stmt);
    return result;
}

std::vector<CandleBar> HistoricalCandleService::parseAngelOneCandleJson(const std::string& jsonBody,
                                                                        std::string& outError) {
    std::vector<CandleBar> bars;
    outError.clear();

    if (jsonBody.empty()) {
        outError = "Empty response from Angel One historical candle API";
        return bars;
    }

    // Check "status":true
    if (jsonBody.find("\"status\":true") == std::string::npos &&
        jsonBody.find("\"status\": true") == std::string::npos) {
        size_t msgPos = jsonBody.find("\"message\":\"");
        if (msgPos != std::string::npos) {
            msgPos += 11;
            size_t end = jsonBody.find('"', msgPos);
            outError = "Angel One historical API: " + jsonBody.substr(msgPos, end - msgPos);
        } else {
            outError = "Angel One historical API returned failure status";
        }
        return bars;
    }

    size_t dataPos = jsonBody.find("\"data\"");
    if (dataPos == std::string::npos) {
        outError = "No data field in Angel One historical candle response";
        return bars;
    }
    size_t arrStart = jsonBody.find('[', dataPos);
    if (arrStart == std::string::npos) {
        return bars;
    }

    // Parse tuples: ["2026-11-30T09:15:00+05:30", 2900.0, 2920.0, 2895.0, 2915.0, 123456]
    size_t pos = arrStart + 1;
    while (pos < jsonBody.size()) {
        size_t rowStart = jsonBody.find('[', pos);
        if (rowStart == std::string::npos) break;
        size_t rowEnd = jsonBody.find(']', rowStart);
        if (rowEnd == std::string::npos) break;

        std::string row = jsonBody.substr(rowStart + 1, rowEnd - rowStart - 1);
        pos = rowEnd + 1;

        // Split 6 comma-separated elements
        std::vector<std::string> cols;
        std::stringstream ss(row);
        std::string item;
        while (std::getline(ss, item, ',')) {
            while (!item.empty() && (item.front() == ' ' || item.front() == '"')) item.erase(item.begin());
            while (!item.empty() && (item.back() == ' ' || item.back() == '"')) item.pop_back();
            cols.push_back(item);
        }
        if (cols.size() >= 6) {
            try {
                CandleBar bar;
                bar.timestamp = parseIso8601ToUtcEpoch(cols[0]);
                bar.open = std::stod(cols[1]);
                bar.high = std::stod(cols[2]);
                bar.low = std::stod(cols[3]);
                bar.close = std::stod(cols[4]);
                bar.volume = static_cast<int64_t>(std::stod(cols[5]));
                bar.source = "ANGEL_ONE_HISTORICAL";
                if (bar.timestamp > 0 && bar.close > 0.0) {
                    bars.push_back(bar);
                }
            } catch (...) {
                // Skip malformed candle row
            }
        }
    }

    std::sort(bars.begin(), bars.end(), [](const CandleBar& a, const CandleBar& b) {
        return a.timestamp < b.timestamp;
    });
    return bars;
}

std::vector<CandleBar> HistoricalCandleService::fetchFromAngelOne(const std::string& apiKey,
                                                                  const std::string& jwtToken,
                                                                  const std::string& exchange,
                                                                  const std::string& exchangeToken,
                                                                  const std::string& interval,
                                                                  const std::string& fromDateStr,
                                                                  const std::string& toDateStr,
                                                                  std::string& outError) {
    outError.clear();
    if (apiKey.empty() || jwtToken.empty() || exchangeToken.empty()) {
        outError = "Angel One historical session credentials unavailable";
        return {};
    }

    std::ostringstream bodySs;
    bodySs << "{"
           << "\"exchange\":\"" << exchange << "\","
           << "\"symboltoken\":\"" << exchangeToken << "\","
           << "\"interval\":\"" << interval << "\","
           << "\"fromdate\":\"" << fromDateStr << "\","
           << "\"todate\":\"" << toDateStr << "\""
           << "}";
    std::string body = bodySs.str();

    HINTERNET hSession = WinHttpOpen(L"MarketSim/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        outError = "WinHttpOpen failed for historical candle request";
        return {};
    }

    HINTERNET hConnect = WinHttpConnect(hSession, L"apiconnect.angelone.in", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        outError = "WinHttpConnect failed for apiconnect.angelone.in";
        return {};
    }

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"POST",
                                            L"/rest/secure/angelbroking/historical/v1/getCandleData",
                                            nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                            WINHTTP_FLAG_SECURE);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        outError = "WinHttpOpenRequest failed for getCandleData";
        return {};
    }

    std::string publicIP = AngelOneLiveConnection::getPublicIP();
    std::string macAddr  = AngelOneLiveConnection::getActiveMacAddress();
    std::string authVal  = (jwtToken.rfind("Bearer ", 0) == 0) ? jwtToken : ("Bearer " + jwtToken);

    std::wstring headers = L"Authorization: " + toWideStr(authVal) + L"\r\n"
                         + L"X-PrivateKey: " + toWideStr(apiKey) + L"\r\n"
                         + L"X-UserType: USER\r\n"
                         + L"X-SourceID: WEB\r\n"
                         + L"X-ClientLocalIP: 127.0.0.1\r\n"
                         + L"X-ClientPublicIP: " + toWideStr(publicIP) + L"\r\n"
                         + L"X-MACAddress: " + toWideStr(macAddr) + L"\r\n"
                         + L"Accept: application/json\r\n"
                         + L"Content-Type: application/json\r\n";

    WinHttpAddRequestHeaders(hRequest, headers.c_str(), static_cast<DWORD>(-1L),
                             WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);

    BOOL bRes = WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                   (LPVOID)body.data(), static_cast<DWORD>(body.size()),
                                   static_cast<DWORD>(body.size()), 0);
    if (!bRes || !WinHttpReceiveResponse(hRequest, nullptr)) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        outError = "Network failure communicating with Angel One historical candle API";
        return {};
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);

    std::string responseBody;
    DWORD bytesAvailable = 0;
    while (WinHttpQueryDataAvailable(hRequest, &bytesAvailable) && bytesAvailable > 0) {
        std::vector<char> buf(bytesAvailable + 1, 0);
        DWORD bytesRead = 0;
        if (WinHttpReadData(hRequest, buf.data(), bytesAvailable, &bytesRead) && bytesRead > 0) {
            responseBody.append(buf.data(), bytesRead);
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    if (statusCode != 200) {
        outError = "Angel One historical API HTTP " + std::to_string(statusCode);
        return {};
    }

    return parseAngelOneCandleJson(responseBody, outError);
}

} // namespace marketsim::market_data
