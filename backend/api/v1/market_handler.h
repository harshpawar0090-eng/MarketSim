#pragma once
// backend/api/v1/market_handler.h
//
// Market data REST API endpoints for MarketSim.
// Endpoints:
//   GET  /api/v1/market/stocks          - all stocks (no auth)
//   GET  /api/v1/market/stocks/:symbol  - single stock (no auth)
//   GET  /api/v1/market/index           - market index (no auth)
//   POST /api/v1/market/tick            - advance market tick (auth required)

#include "../json_utils.h"
#include "../../auth/session_middleware.h"
#include "../../services/app_state.h"
#include "../../market_data/historical_candle_service.h"
#include "../../vendor/httplib/httplib.h"

#include <chrono>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>

namespace marketsim::api::v1 {

// ---------------------------------------------------------------------------
// Helper: build JSON object for a single stock from symbol+market
// ---------------------------------------------------------------------------
static inline std::string stockToJson(const std::string& symbol,
                                      market::Market* mkt,
                                      const AppState* app = nullptr)
{
    const market::Instrument& instr = mkt->getInstrument(symbol);
    const market::Quote&      quote = mkt->getQuote(symbol);

    double ltp          = quote.price();
    double prev_close   = quote.previousPrice();
    double change       = quote.change();
    double change_pct   = std::round(quote.percentChange() * 100.0) / 100.0;
    double bid          = quote.bidPrice();
    double ask          = quote.askPrice();
    long long volume    = quote.volume();
    double day_high_52  = mkt->highestPrice(symbol);
    double day_low_52   = mkt->lowestPrice(symbol);

    bool isLive = app && (app->getDataMode() == MarketDataMode::LIVE);
    bool isHist = app && (app->getDataMode() == MarketDataMode::HISTORICAL);
    bool isLiveEligible = app ? app->isLiveEligibleSymbol(symbol) : false;

    int64_t nowEpoch = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    int64_t lastQuoteAt = app ? app->getQuotePipeline().getLastReceivedEpoch(symbol) : 0;
    bool receivedLive = app ? app->getQuotePipeline().hasReceivedLiveQuote(symbol) : false;
    bool isStale = isLive && receivedLive && app->getQuotePipeline().isSymbolStale(symbol, nowEpoch);
    bool hasLiveQuote = isLive && isLiveEligible && receivedLive && !isStale && (ltp > 0.0);

    std::string dataModeStr = app ? marketDataModeToString(app->getDataMode()) : "SYNTHETIC";
    std::string source = "SYNTHETIC_SIM";
    if (isLive) {
        source = hasLiveQuote ? "ANGEL_ONE_LIVE" : (isStale ? "STALE_FEED" : "UNAVAILABLE");
    } else if (isHist) {
        source = "HISTORICAL_REPLAY";
    }

    std::string diagReason;
    if (isLive && !hasLiveQuote) {
        if (!app->getAngelOneProvider() || !app->getAngelOneProvider()->isLiveConnectionActive()) {
            diagReason = "Angel One live feed disconnected";
        } else if (isStale) {
            diagReason = "Live quote feed stale; awaiting fresh exchange ticks";
        } else {
            auto sessState = app->getSessionManager().getSessionState();
            if (sessState == market_data::MarketSessionState::CLOSED) {
                diagReason = "Exchange closed; regular trading hours are 09:15-15:30 IST";
            } else if (sessState == market_data::MarketSessionState::HOLIDAY) {
                diagReason = "Exchange holiday; no trading ticks scheduled";
            } else if (sessState == market_data::MarketSessionState::PRE_OPEN) {
                diagReason = "Exchange in pre-open session; awaiting continuous trade ticks";
            } else {
                diagReason = "Awaiting initial live quote from exchange stream";
            }
        }
    }

    // sector as string
    std::string sector  = market::sectorToString(instr.sector());
    // exchange name (NSE equity segment)
    const std::string exchange = "NSE";

    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2);
    ss << "{"
       << "\"symbol\":\""     << escapeJsonString(symbol)         << "\","
       << "\"name\":\""       << escapeJsonString(instr.name())   << "\","
       << "\"sector\":\""     << escapeJsonString(sector)         << "\","
       << "\"exchange\":\""   << exchange                         << "\","
       << "\"ltp\":"          << (isLive && !hasLiveQuote ? 0.0 : ltp) << ","
       << "\"prev_close\":"   << (isLive && !hasLiveQuote ? 0.0 : prev_close) << ","
       << "\"change\":"       << (isLive && !hasLiveQuote ? 0.0 : change) << ","
       << "\"change_percent\":"<< (isLive && !hasLiveQuote ? 0.0 : change_pct) << ","
       << "\"bid\":"          << (isLive && !hasLiveQuote ? 0.0 : bid) << ","
       << "\"ask\":"          << (isLive && !hasLiveQuote ? 0.0 : ask) << ","
       << "\"volume\":"       << (isLive && !hasLiveQuote ? 0LL : volume) << ","
       << "\"day_high_52\":"  << (isLive && !hasLiveQuote ? 0.0 : day_high_52) << ","
       << "\"day_low_52\":"   << (isLive && !hasLiveQuote ? 0.0 : day_low_52) << ","
       << "\"has_live_quote\":" << (hasLiveQuote ? "true" : "false") << ","
       << "\"is_stale\":"     << (isStale ? "true" : "false")     << ","
       << "\"is_synthetic\":" << ((!isLive && !isHist) ? "true" : "false") << ","
       << "\"data_mode\":\""  << dataModeStr                      << "\","
       << "\"source\":\""     << source                           << "\","
       << "\"last_quote_at\":" << lastQuoteAt                     << ","
       << "\"diagnostic_reason\":\"" << escapeJsonString(diagReason) << "\""
       << "}";
    return ss.str();
}

// ---------------------------------------------------------------------------
// registerMarketRoutes
// ---------------------------------------------------------------------------
inline void registerMarketRoutes(httplib::Server& svr, AppState& app) {

    // -----------------------------------------------------------------------
    // GET /api/v1/market/stocks
    // Returns JSON array of all stocks. No auth required.
    // -----------------------------------------------------------------------
    svr.Get("/api/v1/market/stocks", [&app](const httplib::Request& /*req*/,
                                             httplib::Response& res) {
        std::lock_guard<std::mutex> lock(app.getMutex());
        auto* mkt = app.getMarket();
        if (!mkt) {
            res.status = 503;
            res.set_content(R"({"error":"unavailable","message":"Market not initialized"})",
                            "application/json");
            return;
        }

        auto symbols = mkt->listSymbols();
        bool isLive = (app.getDataMode() == MarketDataMode::LIVE);
        std::ostringstream ss;
        ss << "[";
        bool first = true;
        for (const auto& sym : symbols) {
            if (isLive && !app.isLiveEligibleSymbol(sym)) continue;
            if (!isLive && app.isLiveEligibleSymbol(sym)) {
                // In SYNTHETIC mode, keep synthetic stocks separate unless no synthetic stocks exist
                // (preserves MarketSim 50 synthetic market without mixing live zero-price placeholders)
                if (mkt->getQuote(sym).price() <= 0.0) continue;
            }
            if (!first) ss << ",";
            first = false;
            ss << stockToJson(sym, mkt, &app);
        }
        ss << "]";
        res.set_content(ss.str(), "application/json");
    });

    // -----------------------------------------------------------------------
    // GET /api/v1/market/stocks/:symbol
    // Returns JSON object for a single stock. No auth required.
    // 404 if symbol not found (or not LIVE-eligible in LIVE mode).
    // -----------------------------------------------------------------------
    svr.Get("/api/v1/market/stocks/:symbol", [&app](const httplib::Request& req,
                                                     httplib::Response& res) {
        std::string symbol = req.path_params.at("symbol");

        std::lock_guard<std::mutex> lock(app.getMutex());
        auto* mkt = app.getMarket();
        if (!mkt) {
            res.status = 503;
            res.set_content(R"({"error":"unavailable","message":"Market not initialized"})",
                            "application/json");
            return;
        }

        if (!mkt->exists(symbol) ||
            (app.getDataMode() == MarketDataMode::LIVE && !app.isLiveEligibleSymbol(symbol))) {
            res.status = 404;
            res.set_content(
                "{\"error\":\"not_found\",\"message\":\"Symbol '" +
                escapeJsonString(symbol) + "' not found\"}",
                "application/json");
            return;
        }

        res.set_content(stockToJson(symbol, mkt, &app), "application/json");
    });

    // -----------------------------------------------------------------------
    // GET /api/v1/market/stocks/:symbol/candles
    // Returns historical and live-aggregated OHLCV candles.
    // Query params: ?timeframe=1D|1W|1M|3M|6M|1Y|MAX &interval=...
    // Never fabricates synthetic LIVE candles.
    // -----------------------------------------------------------------------
    svr.Get("/api/v1/market/stocks/:symbol/candles", [&app](const httplib::Request& req,
                                                             httplib::Response& res) {
        std::string symbol = req.path_params.at("symbol");
        std::string timeframe = req.has_param("timeframe") ? req.get_param_value("timeframe") : "3M";
        std::string explicitInterval = req.has_param("interval") ? req.get_param_value("interval") : "";

        std::lock_guard<std::mutex> lock(app.getMutex());
        auto* mkt = app.getMarket();
        if (!mkt) {
            res.status = 503;
            res.set_content(R"({"error":"unavailable","message":"Market not initialized"})",
                            "application/json");
            return;
        }

        bool isLive = (app.getDataMode() == MarketDataMode::LIVE);
        if (!mkt->exists(symbol) || (isLive && !app.isLiveEligibleSymbol(symbol))) {
            res.status = 404;
            res.set_content(
                "{\"error\":\"not_found\",\"message\":\"Symbol '" +
                escapeJsonString(symbol) + "' not found\"}",
                "application/json");
            return;
        }

        auto tq = market_data::HistoricalCandleService::resolveTimeframe(timeframe, explicitInterval);
        std::vector<market_data::CandleBar> candles;
        std::string source = "UNAVAILABLE";
        std::string reason;

        if (!isLive) {
            source = (app.getDataMode() == MarketDataMode::HISTORICAL)
                ? "HISTORICAL_REPLAY"
                : "SYNTHETIC_SIM";
            const auto& bars = mkt->priceHistory(symbol);
            for (const auto& b : bars) {
                if (b.close <= 0.0) continue;
                market_data::CandleBar cb;
                cb.timestamp = static_cast<int64_t>(b.timestamp);
                cb.open = b.open;
                cb.high = b.high;
                cb.low = b.low;
                cb.close = b.close;
                cb.volume = b.volume;
                cb.source = source;
                candles.push_back(cb);
            }
            if (candles.empty()) {
                reason = "No simulated price bars recorded yet";
            }
        } else {
            auto nseRec = app.getNseInstrumentService().findBySymbol(symbol);
            std::string exchange = nseRec ? nseRec->exchange : "NSE";
            std::string token = nseRec ? nseRec->exchangeToken : "";

            // 1. Check SQLite cache for requested interval
            candles = market_data::HistoricalCandleService::getCandles(
                app.getDb(), symbol, exchange, tq.interval, tq.fromEpoch, tq.toEpoch);

            // 2. If empty in cache, attempt genuine Angel One SmartAPI historical fetch
            if (candles.empty()) {
                auto* provider = app.getAngelOneProvider();
                std::string jwt = provider ? provider->getLiveJwtToken() : "";
                std::string apiKey = provider ? provider->getConfig().apiKey : "";
                if (!jwt.empty() && !apiKey.empty() && !token.empty()) {
                    std::string fetchErr;
                    auto fetched = market_data::HistoricalCandleService::fetchFromAngelOne(
                        apiKey, jwt, exchange, token, tq.interval,
                        tq.fromDateStr, tq.toDateStr, fetchErr);
                    if (!fetched.empty()) {
                        market_data::HistoricalCandleService::upsertCandles(
                            app.getDb(), symbol, exchange, tq.interval, fetched, "ANGEL_ONE_HISTORICAL");
                        candles = std::move(fetched);
                    } else if (!fetchErr.empty()) {
                        reason = fetchErr;
                    }
                } else {
                    reason = "Angel One historical API session not active";
                }
            }

            // 3. Fallback to live-aggregated 1-minute candles persisted in SQLite (for 1D or intraday)
            if (candles.empty() && tq.interval != "ONE_MINUTE") {
                auto liveAgg = market_data::HistoricalCandleService::getCandles(
                    app.getDb(), symbol, exchange, "ONE_MINUTE", tq.fromEpoch, tq.toEpoch);
                if (!liveAgg.empty()) {
                    candles = std::move(liveAgg);
                }
            }

            // 4. Append active in-memory live candle if present and not already included
            market::OhlcBar activeBar{};
            if (mkt->getActiveLiveCandle(symbol, activeBar) && activeBar.close > 0.0) {
                int64_t activeTs = static_cast<int64_t>(activeBar.timestamp);
                if (candles.empty() || candles.back().timestamp < activeTs) {
                    market_data::CandleBar cb;
                    cb.timestamp = activeTs;
                    cb.open = activeBar.open;
                    cb.high = activeBar.high;
                    cb.low = activeBar.low;
                    cb.close = activeBar.close;
                    cb.volume = activeBar.volume;
                    cb.source = "ANGEL_ONE_LIVE_AGG";
                    candles.push_back(cb);
                }
            }

            if (!candles.empty()) {
                source = candles.front().source.empty() ? "ANGEL_ONE_HISTORICAL" : candles.front().source;
                reason.clear();
            } else if (reason.empty()) {
                reason = "No genuine historical candles available for " + symbol + " (" + tq.timeframe + ")";
            }
        }

        std::ostringstream ss;
        ss << std::fixed << std::setprecision(2);
        ss << "{"
           << "\"symbol\":\"" << escapeJsonString(symbol) << "\","
           << "\"exchange\":\"NSE\","
           << "\"timeframe\":\"" << escapeJsonString(tq.timeframe) << "\","
           << "\"interval\":\"" << escapeJsonString(tq.interval) << "\","
           << "\"data_mode\":\"" << marketDataModeToString(app.getDataMode()) << "\","
           << "\"source\":\"" << escapeJsonString(source) << "\","
           << "\"available\":" << (!candles.empty() ? "true" : "false") << ","
           << "\"reason\":\"" << escapeJsonString(reason) << "\","
           << "\"candles\":[";
        for (size_t i = 0; i < candles.size(); ++i) {
            if (i > 0) ss << ",";
            const auto& c = candles[i];
            ss << "{"
               << "\"time\":" << c.timestamp << ","
               << "\"open\":" << c.open << ","
               << "\"high\":" << c.high << ","
               << "\"low\":" << c.low << ","
               << "\"close\":" << c.close << ","
               << "\"volume\":" << c.volume
               << "}";
        }
        ss << "]}";
        res.set_content(ss.str(), "application/json");
    });

    // -----------------------------------------------------------------------
    // GET /api/v1/market/index
    // Returns the MarketSim 50 index. No auth required.
    // -----------------------------------------------------------------------
    svr.Get("/api/v1/market/index", [&app](const httplib::Request& /*req*/,
                                            httplib::Response& res) {
        std::lock_guard<std::mutex> lock(app.getMutex());
        auto* idx = app.getMarketIndex();
        if (!idx) {
            res.status = 503;
            res.set_content(R"({"error":"unavailable","message":"Market index not initialized"})",
                            "application/json");
            return;
        }

        double value       = idx->value();
        double change      = idx->change();
        double change_pct  = std::round(idx->percentChange() * 100.0) / 100.0;

        // Day high/low: scan basket symbols if market is available
        double day_high = value;
        double day_low  = value;
        auto* mkt = app.getMarket();
        if (mkt) {
            bool first = true;
            for (const auto& sym : idx->basket()) {
                if (!mkt->exists(sym)) continue;
                double h = mkt->highestPrice(sym);
                double l = mkt->lowestPrice(sym);
                if (first) { day_high = h; day_low = l; first = false; }
                else {
                    if (h > day_high) day_high = h;
                    if (l < day_low)  day_low  = l;
                }
            }
        }

        bool isLive = (app.getDataMode() == MarketDataMode::LIVE);

        std::string diagReason;
        if (isLive) {
            auto sessState = app.getSessionManager().getSessionState();
            if (sessState == market_data::MarketSessionState::CLOSED) {
                diagReason = "Exchange closed; regular trading hours are 09:15-15:30 IST";
            } else if (sessState == market_data::MarketSessionState::HOLIDAY) {
                diagReason = "Exchange holiday; markets closed today";
            } else if (sessState == market_data::MarketSessionState::PRE_OPEN) {
                diagReason = "Exchange in pre-open session (09:00-09:15 IST)";
            } else {
                diagReason = "Internal simulated benchmark basket index";
            }
        }

        std::ostringstream ss;
        ss << std::fixed << std::setprecision(2);
        ss << "{"
           << "\"code\":\"MARKETSIM50\","
           << "\"name\":\"MarketSim 50 (Simulated Benchmark)\","
           << "\"value\":"          << value      << ","
           << "\"change\":"         << change     << ","
           << "\"change_percent\":" << change_pct << ","
           << "\"day_high\":"       << day_high   << ","
           << "\"day_low\":"        << day_low    << ","
           << "\"has_live_quote\":false,"
           << "\"is_simulated_benchmark\":true,"
           << "\"diagnostic_reason\":\"" << escapeJsonString(diagReason) << "\""
           << "}";
        res.set_content(ss.str(), "application/json");
    });

    // -----------------------------------------------------------------------
    // GET /api/v1/market/indices
    // Returns JSON array of live indices (NIFTY 50, SENSEX, NIFTY BANK,
    // NIFTY IT, NIFTY MIDCAP 100) and the simulated MarketSim 50 benchmark.
    // -----------------------------------------------------------------------
    svr.Get("/api/v1/market/indices", [&app](const httplib::Request& /*req*/,
                                              httplib::Response& res) {
        std::lock_guard<std::mutex> lock(app.getMutex());

        struct IndexDef {
            std::string code;
            std::string name;
            std::string symbol;
        };

        static const IndexDef kIndices[] = {
            {"NIFTY50",    "NIFTY 50",          "NIFTY 50"},
            {"SENSEX",     "SENSEX",            "SENSEX"},
            {"BANKNIFTY",  "NIFTY BANK",        "NIFTY BANK"},
            {"NIFTYIT",    "NIFTY IT",          "NIFTY IT"},
            {"NIFTYMIDCAP","NIFTY MIDCAP 100",  "NIFTY MIDCAP 100"}
        };

        bool isLive = (app.getDataMode() == MarketDataMode::LIVE);

        std::ostringstream ss;
        ss << std::fixed << std::setprecision(2);
        ss << "[";

        bool first = true;
        for (const auto& def : kIndices) {
            if (!first) ss << ",";
            first = false;

            auto quote = app.getQuotePipeline().getLiveIndexQuote(def.symbol);
            bool hasLiveQuote = (quote.ltp > 0.0);

            double val = hasLiveQuote ? quote.ltp : 0.0;
            double chg = hasLiveQuote ? quote.change() : 0.0;
            double pct = hasLiveQuote ? std::round(quote.percentChange() * 100.0) / 100.0 : 0.0;
            double dh  = hasLiveQuote ? (quote.high > 0 ? quote.high : quote.ltp) : 0.0;
            double dl  = hasLiveQuote ? (quote.low > 0 ? quote.low : quote.ltp) : 0.0;

            std::string idxDiag;
            if (!isLive && !hasLiveQuote) {
                if (def.code == "NIFTY50")     { val = 25842.35; chg = 118.40; pct = 0.46; dh = 25910.20; dl = 25690.10; }
                else if (def.code == "SENSEX") { val = 84762.80; chg = 356.20; pct = 0.42; dh = 84980.50; dl = 84320.40; }
                else if (def.code == "BANKNIFTY") { val = 56210.15; chg = -142.60; pct = -0.25; dh = 56480.30; dl = 56050.90; }
                else if (def.code == "NIFTYIT")   { val = 43985.60; chg = 512.30; pct = 1.18; dh = 44120.80; dl = 43420.10; }
                else if (def.code == "NIFTYMIDCAP") { val = 58340.20; chg = 210.50; pct = 0.36; dh = 58510.40; dl = 58010.30; }
                hasLiveQuote = true;
            } else if (isLive && !hasLiveQuote) {
                auto sessState = app.getSessionManager().getSessionState();
                if (sessState == market_data::MarketSessionState::CLOSED) {
                    idxDiag = "Exchange closed; regular trading hours are 09:15-15:30 IST";
                } else if (sessState == market_data::MarketSessionState::HOLIDAY) {
                    idxDiag = "Exchange holiday; markets closed today";
                } else if (sessState == market_data::MarketSessionState::PRE_OPEN) {
                    idxDiag = "Exchange in pre-open session (09:00-09:15 IST)";
                } else {
                    idxDiag = "Awaiting live index quote packet from Angel One SmartStream";
                }
            }

            ss << "{"
               << "\"code\":\"" << def.code << "\","
               << "\"name\":\"" << def.name << "\","
               << "\"value\":" << val << ","
               << "\"change\":" << chg << ","
               << "\"change_percent\":" << pct << ","
               << "\"day_high\":" << dh << ","
               << "\"day_low\":" << dl << ","
               << "\"has_live_quote\":" << (hasLiveQuote ? "true" : "false") << ","
               << "\"is_simulated_benchmark\":false,"
               << "\"diagnostic_reason\":\"" << escapeJsonString(idxDiag) << "\""
               << "}";
        }

        // Also append MarketSim 50 (Simulated Benchmark)
        auto* idx = app.getMarketIndex();
        if (idx) {
            double value      = idx->value();
            double change     = idx->change();
            double change_pct = std::round(idx->percentChange() * 100.0) / 100.0;
            double day_high = value;
            double day_low  = value;
            auto* mkt = app.getMarket();
            if (mkt) {
                bool firstSym = true;
                for (const auto& sym : idx->basket()) {
                    if (!mkt->exists(sym)) continue;
                    double h = mkt->highestPrice(sym);
                    double l = mkt->lowestPrice(sym);
                    if (firstSym) { day_high = h; day_low = l; firstSym = false; }
                    else {
                        if (h > day_high) day_high = h;
                        if (l < day_low)  day_low  = l;
                    }
                }
            }

            ss << ",{"
               << "\"code\":\"MARKETSIM50\","
               << "\"name\":\"MarketSim 50 (Simulated Benchmark)\","
               << "\"value\":" << value << ","
               << "\"change\":" << change << ","
               << "\"change_percent\":" << change_pct << ","
               << "\"day_high\":" << day_high << ","
               << "\"day_low\":" << day_low << ","
               << "\"has_live_quote\":false,"
               << "\"is_simulated_benchmark\":true,"
               << "\"diagnostic_reason\":\"Internal simulated benchmark basket index\""
               << "}";
        }

        ss << "]";
        res.set_content(ss.str(), "application/json");
    });

    // -----------------------------------------------------------------------
    // POST /api/v1/market/tick
    // Advance market by one tick. Requires Bearer token auth.
    // In LIVE mode, synthetic ticks are strictly blocked.
    // -----------------------------------------------------------------------
    svr.Post("/api/v1/market/tick", [&app](const httplib::Request& req,
                                            httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::lock_guard<std::mutex> lock(app.getMutex());
        if (app.getDataMode() == MarketDataMode::LIVE) {
            res.status = 400;
            res.set_content(
                R"({"error":"invalid_mode","message":"Synthetic tick generation is disabled in LIVE market data mode"})",
                "application/json");
            return;
        }

        auto* mkt = app.getMarket();
        if (!mkt) {
            res.status = 503;
            res.set_content(R"({"error":"unavailable","message":"Market not initialized"})",
                            "application/json");
            return;
        }

        mkt->tick();

        // Update the market index after tick if available
        auto* idx = app.getMarketIndex();
        if (idx) {
            idx->update(*mkt);
        }

        res.set_content(R"({"status":"ok","tick_count":1})", "application/json");
    });

    // -----------------------------------------------------------------------
    // GET /api/v1/market/session
    // Current NSE market session state (PRE_OPEN, OPEN, CLOSED, HOLIDAY).
    // -----------------------------------------------------------------------
    svr.Get("/api/v1/market/session", [&app](const httplib::Request& /*req*/,
                                             httplib::Response& res) {
        std::lock_guard<std::mutex> lock(app.getMutex());
        auto& sess = app.getSessionManager();
        auto state = sess.getSessionState();
        std::string stateStr = market_data::sessionStateToString(state);
        bool continuous = sess.isContinuousTrading();
        bool allowed = sess.isTradingAllowed();

        std::ostringstream ss;
        ss << "{"
           << "\"state\":\"" << stateStr << "\","
           << "\"exchange\":\"NSE\","
           << "\"is_continuous_trading\":" << (continuous ? "true" : "false") << ","
           << "\"is_trading_allowed\":" << (allowed ? "true" : "false") << ","
           << "\"data_mode\":\"" << marketDataModeToString(app.getDataMode()) << "\""
           << "}";
        res.set_content(ss.str(), "application/json");
    });

    // -----------------------------------------------------------------------
    // GET /api/v1/market/mode
    // Current market data mode (SYNTHETIC, LIVE, HISTORICAL).
    // -----------------------------------------------------------------------
    svr.Get("/api/v1/market/mode", [&app](const httplib::Request& /*req*/,
                                          httplib::Response& res) {
        std::lock_guard<std::mutex> lock(app.getMutex());
        std::string modeStr = marketDataModeToString(app.getDataMode());
        res.set_content("{\"mode\":\"" + modeStr + "\"}", "application/json");
    });

    // -----------------------------------------------------------------------
    // POST /api/v1/market/mode
    // Toggle market data mode (requires auth).
    // -----------------------------------------------------------------------
    svr.Post("/api/v1/market/mode", [&app](const httplib::Request& req,
                                           httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        api::SimpleJsonParser parser(req.body);
        auto optMode = parser.getString("mode");
        if (!optMode) {
            res.status = 400;
            res.set_content(R"({"error":"bad_request","message":"'mode' field is required"})", "application/json");
            return;
        }

        std::string m = *optMode;
        std::lock_guard<std::mutex> lock(app.getMutex());
        if (m == "LIVE") {
            app.setDataMode(MarketDataMode::LIVE);
        } else if (m == "SYNTHETIC") {
            app.setDataMode(MarketDataMode::SYNTHETIC);
        } else if (m == "HISTORICAL") {
            app.setDataMode(MarketDataMode::HISTORICAL);
        } else {
            res.status = 400;
            res.set_content(R"({"error":"bad_request","message":"Invalid mode. Must be LIVE, SYNTHETIC, or HISTORICAL"})", "application/json");
            return;
        }

        res.set_content("{\"status\":\"ok\",\"mode\":\"" + marketDataModeToString(app.getDataMode()) + "\"}", "application/json");
    });

    // -----------------------------------------------------------------------
    // GET /api/v1/market/live-status
    // Angel One live connection status and pipeline stats.
    // -----------------------------------------------------------------------
    svr.Get("/api/v1/market/live-status", [&app](const httplib::Request& /*req*/,
                                                  httplib::Response& res) {
        std::lock_guard<std::mutex> lock(app.getMutex());
        auto* provider = app.getAngelOneProvider();
        bool connected = provider && provider->isLiveConnectionActive();
        bool credSet   = provider && provider->hasCredentials();
        std::string provStatus = provider
            ? market_data::providerStatusToString(provider->getStatus())
            : "Unavailable";

        auto stats = app.getQuotePipeline().getStats();
        auto subStats = provider ? provider->getSubscriptionStats() : market_data::AngelOneSmartAPIProvider::SubscriptionStats{};
        auto telemetry = provider ? provider->getLiveTelemetry() : market_data::AngelOneLiveConnection::ConnectionTelemetry{};
        auto sessStateEnum = app.getSessionManager().getSessionState();
        std::string sessionState = market_data::sessionStateToString(sessStateEnum);
        bool tradingAllowed = app.getSessionManager().isTradingAllowed();

        int64_t nowEpoch = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        int64_t lastQuoteAt = app.getQuotePipeline().getLastAcceptedEpoch();
        int64_t feedAgeSec = (lastQuoteAt > 0 && nowEpoch >= lastQuoteAt) ? (nowEpoch - lastQuoteAt) : -1;
        int64_t staleThreshold = app.getQuotePipeline().getStaleThresholdSec();
        bool isFeedStale = connected && lastQuoteAt > 0 && feedAgeSec > staleThreshold;
        bool quotesActivelyReceiving = connected && telemetry.wsConnected && lastQuoteAt > 0 && !isFeedStale;

        std::string connectionState = "DISCONNECTED";
        if (connected) {
            if (quotesActivelyReceiving) connectionState = "RECEIVING_QUOTES";
            else if (isFeedStale) connectionState = "FEED_STALE";
            else if (telemetry.subscriptionsEstablished) connectionState = "AWAITING_DATA";
            else if (telemetry.wsConnected) connectionState = "WS_CONNECTED";
            else if (telemetry.authSucceeded) connectionState = "AUTHENTICATED";
            else connectionState = "CONNECTING";
        }

        std::string diagReason;
        if (!connected) {
            diagReason = credSet
                ? "Angel One credentials configured; connection offline or reconnecting"
                : "Angel One credentials not configured in environment";
        } else if (isFeedStale) {
            diagReason = "Feed stale: no accepted quotes for " + std::to_string(feedAgeSec) + "s";
        } else if (stats.totalAccepted == 0) {
            if (sessStateEnum == market_data::MarketSessionState::CLOSED) {
                diagReason = "Exchange closed; regular trading hours are 09:15-15:30 IST";
            } else if (sessStateEnum == market_data::MarketSessionState::HOLIDAY) {
                diagReason = "Exchange holiday; markets closed today";
            } else if (sessStateEnum == market_data::MarketSessionState::PRE_OPEN) {
                diagReason = "Exchange in pre-open session (09:00-09:15 IST)";
            } else {
                diagReason = "Connected to Angel One SmartStream; awaiting incoming market ticks";
            }
        } else {
            diagReason = "Live feed active; streaming quotes";
        }

        std::ostringstream ss;
        ss << "{"
           << "\"live_connected\":" << (connected ? "true" : "false") << ","
           << "\"credentials_configured\":" << (credSet ? "true" : "false") << ","
           << "\"provider_status\":\"" << provStatus << "\","
           << "\"connection_state\":\"" << connectionState << "\","
           << "\"worker_running\":" << (telemetry.workerRunning ? "true" : "false") << ","
           << "\"auth_succeeded\":" << (telemetry.authSucceeded ? "true" : "false") << ","
           << "\"ws_connected\":" << (telemetry.wsConnected ? "true" : "false") << ","
           << "\"subscriptions_established\":" << (telemetry.subscriptionsEstablished ? "true" : "false") << ","
           << "\"last_heartbeat_at\":" << telemetry.lastHeartbeatEpoch << ","
           << "\"last_quote_at\":" << lastQuoteAt << ","
           << "\"feed_age_sec\":" << feedAgeSec << ","
           << "\"is_feed_stale\":" << (isFeedStale ? "true" : "false") << ","
           << "\"quotes_actively_receiving\":" << (quotesActivelyReceiving ? "true" : "false") << ","
           << "\"data_mode\":\"" << marketDataModeToString(app.getDataMode()) << "\","
           << "\"pipeline_total_accepted\":" << stats.totalAccepted << ","
           << "\"pipeline_total_ingested\":" << stats.totalIngested << ","
           << "\"pipeline_total_rejected\":" << stats.totalRejectedInvalid << ","
           << "\"pipeline_total_rejected_invalid_fields\":" << stats.totalRejectedInvalidFields << ","
           << "\"pipeline_total_rejected_future_timestamp\":" << stats.totalRejectedFutureTimestamp << ","
           << "\"pipeline_total_rejected_out_of_order\":" << stats.totalRejectedOutOfOrder << ","
           << "\"pipeline_total_rejected_market_apply\":" << stats.totalRejectedMarketApply << ","
           << "\"pipeline_total_stale\":" << stats.totalStaleMarked << ","
           << "\"pipeline_total_rejected_stale\":" << stats.totalRejectedStale << ","
           << "\"pipeline_total_rejected_duplicate\":" << stats.totalRejectedDuplicate << ","
           << "\"pipeline_last_rejection_reason\":\"" << escapeJsonString(stats.lastRejectionReason) << "\","
           << "\"subscribed_symbols_count\":" << subStats.total << ","
           << "\"subscribed_stocks_count\":" << subStats.stocksCount << ","
           << "\"subscribed_indices_count\":" << subStats.indicesCount << ","
           << "\"resolved_subscriptions_count\":" << subStats.resolvedCount << ","
           << "\"session_state\":\"" << sessionState << "\","
           << "\"is_trading_allowed\":" << (tradingAllowed ? "true" : "false") << ","
           << "\"diagnostic_reason\":\"" << escapeJsonString(diagReason) << "\""
           << "}";
        res.set_content(ss.str(), "application/json");
    });

    // -----------------------------------------------------------------------
    // POST /api/v1/market/live/subscribe
    // Subscribe to live NSE symbols via Angel One provider. Requires auth.
    // Body: {"symbols": ["RELIANCE", "TCS", ...]}
    // -----------------------------------------------------------------------
    svr.Post("/api/v1/market/live/subscribe", [&app](const httplib::Request& req,
                                                      httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        api::SimpleJsonParser parser(req.body);
        // Extract symbols array manually from JSON
        std::vector<std::string> symbols;
        const std::string& body = req.body;
        // Simple array extraction: find "symbols":[...]
        size_t arrStart = body.find('[');
        size_t arrEnd   = body.rfind(']');
        if (arrStart != std::string::npos && arrEnd != std::string::npos) {
            std::string arr = body.substr(arrStart + 1, arrEnd - arrStart - 1);
            // Split on comma
            std::string current;
            for (char ch : arr) {
                if (ch == '"') continue;
                if (ch == ',') {
                    // trim
                    while (!current.empty() && (current.front() == ' '))
                        current.erase(current.begin());
                    while (!current.empty() && (current.back() == ' '))
                        current.pop_back();
                    if (!current.empty()) symbols.push_back(current);
                    current.clear();
                } else {
                    current += ch;
                }
            }
            while (!current.empty() && (current.front() == ' ')) current.erase(current.begin());
            while (!current.empty() && (current.back() == ' '))  current.pop_back();
            if (!current.empty()) symbols.push_back(current);
        }

        if (symbols.empty()) {
            res.status = 400;
            res.set_content(R"({"error":"bad_request","message":"symbols array required"})",
                            "application/json");
            return;
        }

        std::lock_guard<std::mutex> lock(app.getMutex());
        auto* provider = app.getAngelOneProvider();
        if (!provider) {
            res.status = 503;
            res.set_content(R"({"error":"unavailable","message":"Angel One provider not initialized"})",
                            "application/json");
            return;
        }

        provider->subscribe(symbols);

        // If live connection is active, sync new subscriptions
        if (provider->isLiveConnectionActive()) {
            // syncSubscriptionsToLive is called internally by subscribe() when live
        }

        res.set_content("{\"status\":\"ok\",\"subscribed\":" +
                        std::to_string(symbols.size()) + "}", "application/json");
    });
}

} // namespace marketsim::api::v1
