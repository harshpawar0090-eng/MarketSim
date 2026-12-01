// backend/market_data/quote_pipeline.cpp
#include "quote_pipeline.h"
#include <chrono>
#include <iostream>

namespace marketsim::market_data {

static void logSanitizedRejection(const char* reasonCode,
                                  const NormalizedQuote& quote,
                                  int64_t nowEpoch,
                                  uint64_t totalRejectedCount) {
    if (totalRejectedCount <= 5 || (totalRejectedCount % 500) == 0) {
        std::cerr << "[QuotePipeline] Rejected quote #" << totalRejectedCount
                  << " reason=" << reasonCode
                  << " symbol=" << quote.symbol
                  << " exchange=" << quote.exchange
                  << " ltp=" << quote.ltp
                  << " ts=" << quote.timestamp
                  << " now=" << nowEpoch << "\n";
    }
}

QuotePipeline::QuotePipeline(int64_t staleThresholdSec, int64_t maxTimeDriftSec)
    : staleThresholdSec_(staleThresholdSec), maxTimeDriftSec_(maxTimeDriftSec) {}

bool QuotePipeline::processQuote(NormalizedQuote quote,
                                  market::Market* market,
                                  market::MarketIndex* marketIndex,
                                  execution::ExecutionService* executionService) {
    std::lock_guard<std::mutex> lock(mtx_);
    stats_.totalIngested++;

    auto nowEpoch = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    // 1. Validation check
    if (!quote.isValid()) {
        stats_.totalRejectedInvalid++;
        stats_.totalRejectedInvalidFields++;
        stats_.lastRejectionReason = "invalid_quote_fields";
        logSanitizedRejection("invalid_quote_fields", quote, nowEpoch, stats_.totalRejectedInvalid);
        return false;
    }

    // 2. Clock & Timestamp sanity check
    if (quote.timestamp <= 0 || quote.timestamp > nowEpoch + maxTimeDriftSec_) {
        stats_.totalRejectedInvalid++;
        stats_.totalRejectedFutureTimestamp++;
        stats_.lastRejectionReason = (quote.timestamp <= 0) ? "non_positive_timestamp" : "future_timestamp_drift";
        logSanitizedRejection(stats_.lastRejectionReason.c_str(), quote, nowEpoch, stats_.totalRejectedInvalid);
        return false;
    }

    // Check if timestamp is severely out of order or duplicate
    auto lastTsIt = lastTimestampBySymbol_.find(quote.symbol);
    if (lastTsIt != lastTimestampBySymbol_.end()) {
        if (quote.timestamp < lastTsIt->second - maxTimeDriftSec_) {
            // Out of order by more than allowable drift window
            stats_.totalRejectedInvalid++;
            stats_.totalRejectedOutOfOrder++;
            stats_.lastRejectionReason = "out_of_order_timestamp";
            logSanitizedRejection("out_of_order_timestamp", quote, nowEpoch, stats_.totalRejectedInvalid);
            return false;
        }
        auto lastLtpIt = lastLtpBySymbol_.find(quote.symbol);
        auto lastVolIt = lastVolumeBySymbol_.find(quote.symbol);
        if (quote.timestamp == lastTsIt->second &&
            lastLtpIt != lastLtpBySymbol_.end() && lastLtpIt->second == quote.ltp &&
            lastVolIt != lastVolumeBySymbol_.end() && lastVolIt->second == quote.volume) {
            stats_.totalRejectedDuplicate++;
            stats_.lastRejectionReason = "duplicate_quote";
            return false;
        }
    }

    // Check staleness against wall clock / received time.
    // Stale quotes MUST NOT update authoritative market prices or trigger order execution.
    if (nowEpoch > quote.timestamp && (nowEpoch - quote.timestamp) > staleThresholdSec_) {
        quote.isStale = true;
        stats_.totalStaleMarked++;
        stats_.totalRejectedStale++;
        stats_.lastRejectionReason = "stale_quote";
        logSanitizedRejection("stale_quote", quote, nowEpoch, stats_.totalRejectedStale);
        for (const auto& listener : listeners_) {
            if (listener) listener(quote);
        }
        return false;
    }

    // Index Quote Routing: If this is an index tick, store in dedicated live index registry
    if (quote.isIndex || quote.symbol == "NIFTY 50" || quote.symbol == "NIFTY BANK" ||
        quote.symbol == "NIFTY IT" || quote.symbol == "NIFTY MIDCAP 100" || quote.symbol == "SENSEX") {
        quote.isIndex = true;
        liveIndices_[quote.symbol] = quote;
        lastTimestampBySymbol_[quote.symbol] = quote.timestamp;
        lastReceivedBySymbol_[quote.symbol] = nowEpoch;
        lastLtpBySymbol_[quote.symbol] = quote.ltp;
        lastVolumeBySymbol_[quote.symbol] = quote.volume;
        lastAcceptedEpoch_ = nowEpoch;
        stats_.totalAccepted++;

        for (const auto& listener : listeners_) {
            if (listener) listener(quote);
        }
        return true;
    }

    // 3. Apply to Market if market pointer provided
    if (market != nullptr) {
        try {
            if (market->exists(quote.symbol)) {
                market->applyLiveQuote(quote.symbol,
                                       quote.ltp,
                                       quote.prevClose,
                                       quote.open,
                                       quote.high,
                                       quote.low,
                                       quote.bid,
                                       quote.ask,
                                       quote.volume,
                                       quote.turnover,
                                       static_cast<std::time_t>(quote.timestamp));
            }
        } catch (...) {
            stats_.totalRejectedInvalid++;
            stats_.totalRejectedMarketApply++;
            stats_.lastRejectionReason = "market_apply_error";
            logSanitizedRejection("market_apply_error", quote, nowEpoch, stats_.totalRejectedInvalid);
            return false;
        }
    }

    // 4. Update MarketIndex if provided
    if (marketIndex != nullptr && market != nullptr) {
        try {
            marketIndex->update(*market);
        } catch (...) {}
    }

    // 5. Trigger ExecutionService updates (evaluates stop triggers & margin calls)
    if (executionService != nullptr) {
        try {
            executionService->onMarketUpdate();
        } catch (...) {}
    }

    // 6. Record timestamp history
    lastTimestampBySymbol_[quote.symbol] = quote.timestamp;
    lastReceivedBySymbol_[quote.symbol] = nowEpoch;
    lastLtpBySymbol_[quote.symbol] = quote.ltp;
    lastVolumeBySymbol_[quote.symbol] = quote.volume;
    lastAcceptedEpoch_ = nowEpoch;
    stats_.totalAccepted++;

    // 7. Dispatch to broadcast listeners (e.g. WebSocket broadcasters)
    for (const auto& listener : listeners_) {
        if (listener) {
            listener(quote);
        }
    }

    return true;
}

bool QuotePipeline::isSymbolStale(const std::string& symbol, int64_t currentEpoch, int64_t timeoutSec) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = lastReceivedBySymbol_.find(symbol);
    if (it == lastReceivedBySymbol_.end()) {
        return true; // Never received
    }
    int64_t effectiveTimeout = (timeoutSec > 0) ? timeoutSec : staleThresholdSec_;
    return (currentEpoch - it->second) > effectiveTimeout;
}

std::vector<std::string> QuotePipeline::getStaleSymbols(int64_t currentEpoch, int64_t timeoutSec) const {
    std::lock_guard<std::mutex> lock(mtx_);
    int64_t effectiveTimeout = (timeoutSec > 0) ? timeoutSec : staleThresholdSec_;
    std::vector<std::string> result;
    for (const auto& [sym, lastRecv] : lastReceivedBySymbol_) {
        if ((currentEpoch - lastRecv) > effectiveTimeout) {
            result.push_back(sym);
        }
    }
    return result;
}

void QuotePipeline::addBroadcastListener(QuoteBroadcastListener listener) {
    std::lock_guard<std::mutex> lock(mtx_);
    listeners_.push_back(std::move(listener));
}

int64_t QuotePipeline::getLastTickTimestamp(const std::string& symbol) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = lastTimestampBySymbol_.find(symbol);
    if (it != lastTimestampBySymbol_.end()) {
        return it->second;
    }
    return 0;
}

NormalizedQuote QuotePipeline::getLiveIndexQuote(const std::string& symbol) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = liveIndices_.find(symbol);
    if (it != liveIndices_.end()) {
        return it->second;
    }
    return {};
}

std::map<std::string, NormalizedQuote> QuotePipeline::getAllLiveIndexQuotes() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return liveIndices_;
}

bool QuotePipeline::hasReceivedLiveQuote(const std::string& symbol) const {
    std::lock_guard<std::mutex> lock(mtx_);
    return lastReceivedBySymbol_.find(symbol) != lastReceivedBySymbol_.end();
}

int64_t QuotePipeline::getLastAcceptedEpoch() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return lastAcceptedEpoch_;
}

int64_t QuotePipeline::getLastReceivedEpoch(const std::string& symbol) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = lastReceivedBySymbol_.find(symbol);
    return (it != lastReceivedBySymbol_.end()) ? it->second : 0;
}

PipelineStats QuotePipeline::getStats() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return stats_;
}

} // namespace marketsim::market_data
