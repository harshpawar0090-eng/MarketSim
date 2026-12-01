#pragma once
// backend/market_data/market_data_provider.h
//
// Provider-independent interface for real-time equity market data.
// Connects to external providers (Angel One SmartAPI, simulated feeds, etc.),
// normalizing incoming data into canonical NormalizedQuote records.

#include <string>
#include <vector>
#include <functional>
#include <memory>
#include <cstdint>
#include <cmath>

namespace marketsim::market_data {

enum class ProviderStatus {
    Disconnected,
    Connecting,
    Connected,
    Reconnecting,
    Failed
};

inline std::string providerStatusToString(ProviderStatus s) {
    switch (s) {
        case ProviderStatus::Disconnected: return "Disconnected";
        case ProviderStatus::Connecting:   return "Connecting";
        case ProviderStatus::Connected:    return "Connected";
        case ProviderStatus::Reconnecting: return "Reconnecting";
        case ProviderStatus::Failed:       return "Failed";
        default:                           return "Unknown";
    }
}

/// Normalized market tick/quote record.
struct NormalizedQuote {
    std::string symbol;
    std::string exchange{"NSE"};
    std::string exchangeToken;
    double ltp{0.0};
    double prevClose{0.0};
    double open{0.0};
    double high{0.0};
    double low{0.0};
    double close{0.0};
    double bid{0.0};
    double ask{0.0};
    long long volume{0};
    double turnover{0.0};
    int64_t timestamp{0};     // Epoch seconds of tick on exchange
    int64_t receivedAt{0};    // Epoch seconds when received by server
    bool isStale{false};
    bool isIndex{false};

    double change() const { return ltp - prevClose; }
    double percentChange() const {
        return (prevClose > 0.0) ? ((change() / prevClose) * 100.0) : 0.0;
    }

    bool isValid() const {
        if (symbol.empty()) return false;
        if (!std::isfinite(ltp) || !std::isfinite(prevClose)) return false;
        if (ltp < 0.0 || prevClose < 0.0) return false;
        if (high < low && high > 0.0 && low > 0.0) return false;
        if (volume < 0) return false;
        return true;
    }
};

using QuoteCallback = std::function<void(const NormalizedQuote&)>;
using StatusCallback = std::function<void(ProviderStatus, const std::string&)>;

class MarketDataProvider {
public:
    virtual ~MarketDataProvider() = default;

    /// Provider identifier (e.g. "AngelOneSmartAPI", "Simulated").
    virtual std::string providerName() const = 0;

    /// Connection lifecycle
    virtual bool connect() = 0;
    virtual void disconnect() = 0;
    virtual bool isConnected() const = 0;
    virtual ProviderStatus getStatus() const = 0;

    /// Subscription management
    virtual void subscribe(const std::vector<std::string>& symbols) = 0;
    virtual void unsubscribe(const std::vector<std::string>& symbols) = 0;
    virtual std::vector<std::string> getSubscriptions() const = 0;

    /// Hooks for quote updates and status alerts
    void setQuoteCallback(QuoteCallback cb) { quoteCallback_ = std::move(cb); }
    void setStatusCallback(StatusCallback cb) { statusCallback_ = std::move(cb); }

protected:
    void emitQuote(const NormalizedQuote& q) {
        if (quoteCallback_) quoteCallback_(q);
    }
    void emitStatus(ProviderStatus st, const std::string& msg) {
        if (statusCallback_) statusCallback_(st, msg);
    }

    QuoteCallback quoteCallback_;
    StatusCallback statusCallback_;
};

} // namespace marketsim::market_data
