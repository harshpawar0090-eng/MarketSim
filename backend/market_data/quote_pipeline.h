#pragma once
// backend/market_data/quote_pipeline.h
//
// Centralized normalized quote update pipeline.
// Ingests, validates, checks for staleness, and routes live ticks to Market,
// ExecutionService (stop orders & margin checks), and WebSocket clients.

#include "market_data_provider.h"
#include "../../Market/Market.h"
#include "../../Market/MarketIndex.h"
#include "../../Execution/ExecutionService.h"

#include <mutex>
#include <map>
#include <string>
#include <vector>
#include <functional>

namespace marketsim::market_data {

struct PipelineStats {
    uint64_t totalIngested{0};
    uint64_t totalAccepted{0};
    uint64_t totalRejectedInvalid{0};
    uint64_t totalRejectedInvalidFields{0};
    uint64_t totalRejectedFutureTimestamp{0};
    uint64_t totalRejectedOutOfOrder{0};
    uint64_t totalRejectedMarketApply{0};
    uint64_t totalStaleMarked{0};
    uint64_t totalRejectedStale{0};
    uint64_t totalRejectedDuplicate{0};
    std::string lastRejectionReason;
};

using QuoteBroadcastListener = std::function<void(const NormalizedQuote&)>;

class QuotePipeline {
public:
    explicit QuotePipeline(int64_t staleThresholdSec = 60, int64_t maxTimeDriftSec = 15);

    /// Main entry point for quote updates from any data provider.
    /// Returns true if accepted and applied; false if rejected (invalid, duplicate, or stale).
    bool processQuote(NormalizedQuote quote,
                      market::Market* market,
                      market::MarketIndex* marketIndex = nullptr,
                      execution::ExecutionService* executionService = nullptr);

    /// Checks if a particular symbol has received a tick within the last timeoutSec seconds.
    bool isSymbolStale(const std::string& symbol, int64_t currentEpoch, int64_t timeoutSec = 60) const;

    /// Returns true if at least one non-stale live quote was accepted for symbol.
    bool hasReceivedLiveQuote(const std::string& symbol) const;

    /// Returns epoch seconds when the last accepted quote was received (0 if none).
    int64_t getLastAcceptedEpoch() const;

    /// Returns epoch seconds when the last accepted quote for symbol was received (0 if none).
    int64_t getLastReceivedEpoch(const std::string& symbol) const;

    /// Returns list of all symbols that are currently stale.
    std::vector<std::string> getStaleSymbols(int64_t currentEpoch, int64_t timeoutSec = 60) const;

    /// Registers a listener (e.g. WebSocketBroadcaster) for processed quotes.
    void addBroadcastListener(QuoteBroadcastListener listener);

    /// Returns the last known timestamp for a symbol.
    int64_t getLastTickTimestamp(const std::string& symbol) const;

    /// Retrieve the latest live index quote for an index symbol.
    NormalizedQuote getLiveIndexQuote(const std::string& symbol) const;

    /// Retrieve all live index quotes.
    std::map<std::string, NormalizedQuote> getAllLiveIndexQuotes() const;

    /// Pipeline operational statistics.
    PipelineStats getStats() const;

    /// Configuration
    void setStaleThresholdSec(int64_t sec) { staleThresholdSec_ = sec; }
    int64_t getStaleThresholdSec() const { return staleThresholdSec_; }

private:
    mutable std::mutex mtx_;
    int64_t staleThresholdSec_{60};
    int64_t maxTimeDriftSec_{15};
    PipelineStats stats_;

    std::map<std::string, int64_t> lastTimestampBySymbol_;
    std::map<std::string, int64_t> lastReceivedBySymbol_;
    std::map<std::string, double> lastLtpBySymbol_;
    std::map<std::string, long long> lastVolumeBySymbol_;
    int64_t lastAcceptedEpoch_{0};
    std::map<std::string, NormalizedQuote> liveIndices_;
    std::vector<QuoteBroadcastListener> listeners_;
};

} // namespace marketsim::market_data
