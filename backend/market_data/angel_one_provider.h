#pragma once
// backend/market_data/angel_one_provider.h
//
// Concrete MarketDataProvider implementation for Angel One SmartAPI.
// Supports credential injection (when provided), token-to-symbol resolution
// via NseInstrumentService, and WebSocket tick parsing.
//
// When credentials are available (from env vars or setConfig), connect()
// starts a live AngelOneLiveConnection background thread.
// When credentials are absent, the provider operates in stub mode (no
// synthetic prices are generated in LIVE mode — quotes come only from
// actual Angel One packets).

#include "market_data_provider.h"
#include "nse_instrument_service.h"
#include "angelone_live_connection.h"

#include <string>
#include <vector>
#include <set>
#include <mutex>
#include <memory>
#include <atomic>

namespace marketsim::market_data {

struct AngelOneConfig {
    std::string apiKey;
    std::string clientCode;
    std::string pin;
    std::string totpSecret;
    std::string feedUrl{"wss://smartapisocket.angelone.in/smart-stream"};
    int reconnectAttempts{5};
    int reconnectDelayMs{1000};
};

class AngelOneSmartAPIProvider : public MarketDataProvider {
public:
    explicit AngelOneSmartAPIProvider(NseInstrumentService* instrumentService = nullptr);
    ~AngelOneSmartAPIProvider() override;

    std::string providerName() const override { return "AngelOneSmartAPI"; }

    bool connect() override;
    void disconnect() override;
    bool isConnected() const override;
    ProviderStatus getStatus() const override;

    void subscribe(const std::vector<std::string>& symbols) override;
    void unsubscribe(const std::vector<std::string>& symbols) override;
    std::vector<std::string> getSubscriptions() const override;

    struct SubscriptionStats {
        size_t total{0};
        size_t stocksCount{0};
        size_t indicesCount{0};
        size_t resolvedCount{0};
    };

    SubscriptionStats getSubscriptionStats() const;

    // Configuration & credentials
    void setConfig(const AngelOneConfig& config);
    const AngelOneConfig& getConfig() const;
    bool hasCredentials() const;

    // Ingest / parse Angel One tick feed (e.g. from SmartAPI WebSocket JSON or Binary)
    // Maps Angel One exchange token to symbol using NseInstrumentService.
    bool parseTickJson(const std::string& jsonString);

    // Direct injection for testing & simulation
    void injectNormalizedQuote(const NormalizedQuote& quote);

    // Simulate connection failure and trigger reconnect loop
    void simulateDisconnectAndReconnect();

    // Live connection control — called after credentials are set.
    // Starts the real Angel One WebSocket background thread.
    bool startLiveConnection();
    void stopLiveConnection();
    bool isLiveConnectionActive() const;
    AngelOneLiveConnection::ConnectionTelemetry getLiveTelemetry() const;
    std::string getLiveJwtToken() const;

    // Load credentials from environment variables and start live connection.
    // Returns true if credentials were found and the connection started.
    bool tryStartFromEnv();

private:
    // Convert subscribed symbols to exchange-token entries using NseInstrumentService,
    // then push them to the live connection.
    void syncSubscriptionsToLive();

    NseInstrumentService* instrumentService_{nullptr};
    AngelOneConfig config_;
    std::atomic<ProviderStatus> status_{ProviderStatus::Disconnected};
    mutable std::mutex mtx_;
    std::set<std::string> subscriptions_;

    std::unique_ptr<AngelOneLiveConnection> liveConnection_;
};

} // namespace marketsim::market_data
