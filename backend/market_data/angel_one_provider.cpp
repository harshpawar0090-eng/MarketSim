// backend/market_data/angel_one_provider.cpp
#include "angel_one_provider.h"
#include "../api/json_utils.h"
#include <chrono>
#include <iostream>

namespace marketsim::market_data {

AngelOneSmartAPIProvider::AngelOneSmartAPIProvider(NseInstrumentService* instrumentService)
    : instrumentService_(instrumentService) {}

AngelOneSmartAPIProvider::~AngelOneSmartAPIProvider() {
    disconnect();
}

bool AngelOneSmartAPIProvider::connect() {
    std::lock_guard<std::mutex> lock(mtx_);
    if (status_ == ProviderStatus::Connected) {
        return true;
    }

    status_ = ProviderStatus::Connecting;
    emitStatus(ProviderStatus::Connecting, "Connecting to Angel One SmartAPI feed...");

    // In production without live network keys, if credentials are empty,
    // we transition to Disconnected or Connected (mock mode).
    if (!config_.apiKey.empty() && !config_.clientCode.empty()) {
        status_ = ProviderStatus::Connected;
        emitStatus(ProviderStatus::Connected, "Connected to Angel One SmartAPI");
        return true;
    } else {
        // Ready for credential injection
        status_ = ProviderStatus::Connected;
        emitStatus(ProviderStatus::Connected, "Angel One SmartAPI Provider initialized (Awaiting Live Credentials)");
        return true;
    }
}

void AngelOneSmartAPIProvider::disconnect() {
    std::lock_guard<std::mutex> lock(mtx_);
    if (status_ != ProviderStatus::Disconnected) {
        status_ = ProviderStatus::Disconnected;
        emitStatus(ProviderStatus::Disconnected, "Disconnected from Angel One SmartAPI");
    }
}

bool AngelOneSmartAPIProvider::isConnected() const {
    return status_ == ProviderStatus::Connected;
}

ProviderStatus AngelOneSmartAPIProvider::getStatus() const {
    return status_.load();
}

void AngelOneSmartAPIProvider::subscribe(const std::vector<std::string>& symbols) {
    std::lock_guard<std::mutex> lock(mtx_);
    for (const auto& s : symbols) {
        subscriptions_.insert(s);
    }
    // Sync newly added symbols to live connection if active
    syncSubscriptionsToLive();
}

void AngelOneSmartAPIProvider::unsubscribe(const std::vector<std::string>& symbols) {
    std::lock_guard<std::mutex> lock(mtx_);
    for (const auto& s : symbols) {
        subscriptions_.erase(s);
    }
}

std::vector<std::string> AngelOneSmartAPIProvider::getSubscriptions() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return std::vector<std::string>(subscriptions_.begin(), subscriptions_.end());
}

AngelOneSmartAPIProvider::SubscriptionStats AngelOneSmartAPIProvider::getSubscriptionStats() const {
    std::lock_guard<std::mutex> lock(mtx_);
    SubscriptionStats stats;
    stats.total = subscriptions_.size();
    if (!instrumentService_) {
        stats.stocksCount = stats.total;
        stats.resolvedCount = stats.total;
        return stats;
    }
    for (const auto& sym : subscriptions_) {
        auto rec = instrumentService_->findBySymbol(sym);
        if (rec && !rec->exchangeToken.empty()) {
            stats.resolvedCount++;
            if (rec->sector == "Index") {
                stats.indicesCount++;
            } else {
                stats.stocksCount++;
            }
        } else {
            stats.stocksCount++;
        }
    }
    return stats;
}

void AngelOneSmartAPIProvider::setConfig(const AngelOneConfig& config) {
    std::lock_guard<std::mutex> lock(mtx_);
    config_ = config;
}

const AngelOneConfig& AngelOneSmartAPIProvider::getConfig() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return config_;
}

bool AngelOneSmartAPIProvider::hasCredentials() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return !config_.apiKey.empty() && !config_.clientCode.empty();
}

bool AngelOneSmartAPIProvider::parseTickJson(const std::string& jsonString) {
    api::SimpleJsonParser parser(jsonString);

    auto optToken = parser.getString("token");
    if (!optToken) {
        auto intToken = parser.getInt64("token");
        if (intToken) {
            optToken = std::to_string(*intToken);
        }
    }

    auto optSymbol = parser.getString("symbol");
    std::string symbol;
    std::string exchange = "NSE";
    std::string tokenStr = optToken ? *optToken : "";

    if (optSymbol) {
        symbol = *optSymbol;
    } else if (instrumentService_ != nullptr && !tokenStr.empty()) {
        auto inst = instrumentService_->findByExchangeToken(exchange, tokenStr);
        if (inst) {
            symbol = inst->symbol;
        }
    }

    if (symbol.empty()) {
        return false; // Unable to map tick to a known instrument symbol
    }

    NormalizedQuote quote;
    quote.symbol = symbol;
    quote.exchange = exchange;
    quote.exchangeToken = tokenStr;

    auto optLtp = parser.getDouble("ltp");
    if (!optLtp) return false;
    quote.ltp = *optLtp;

    auto optPrev = parser.getDouble("prev_close");
    if (!optPrev) optPrev = parser.getDouble("close");
    quote.prevClose = optPrev ? *optPrev : quote.ltp;

    auto optOpen = parser.getDouble("open");
    quote.open = optOpen ? *optOpen : quote.ltp;

    auto optHigh = parser.getDouble("high");
    quote.high = optHigh ? *optHigh : quote.ltp;

    auto optLow = parser.getDouble("low");
    quote.low = optLow ? *optLow : quote.ltp;

    auto optBid = parser.getDouble("bid");
    quote.bid = optBid ? *optBid : quote.ltp;

    auto optAsk = parser.getDouble("ask");
    quote.ask = optAsk ? *optAsk : quote.ltp;

    auto optVol = parser.getInt64("volume");
    if (!optVol) optVol = parser.getInt64("vol");
    quote.volume = optVol ? *optVol : 0;

    auto optTo = parser.getDouble("turnover");
    quote.turnover = optTo ? *optTo : (quote.ltp * static_cast<double>(quote.volume));

    auto optTs = parser.getInt64("timestamp");
    auto nowEpoch = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    int64_t rawTs = optTs ? *optTs : nowEpoch;
    if (rawTs >= 1000000000000LL) rawTs /= 1000LL;
    quote.timestamp = rawTs > 0 ? rawTs : nowEpoch;
    quote.receivedAt = nowEpoch;

    emitQuote(quote);
    return true;
}

void AngelOneSmartAPIProvider::injectNormalizedQuote(const NormalizedQuote& quote) {
    emitQuote(quote);
}

void AngelOneSmartAPIProvider::simulateDisconnectAndReconnect() {
    status_ = ProviderStatus::Reconnecting;
    emitStatus(ProviderStatus::Reconnecting, "Connection to Angel One SmartAPI lost. Reconnecting...");

    status_ = ProviderStatus::Connected;
    emitStatus(ProviderStatus::Connected, "Reconnected successfully to Angel One SmartAPI");
}

// ---------------------------------------------------------------------------
// Live connection management
// ---------------------------------------------------------------------------

bool AngelOneSmartAPIProvider::tryStartFromEnv() {
    AngelOneLiveCredentials creds;
    if (!env::loadCredentials(creds)) {
        return false;  // Credentials not configured
    }

    // Mirror env creds into config_ (without exposing them further)
    {
        std::lock_guard<std::mutex> lock(mtx_);
        config_.apiKey     = creds.apiKey;
        config_.clientCode = creds.clientCode;
        config_.pin        = creds.pin;
        config_.totpSecret = creds.totpSecret;
    }

    return startLiveConnection();
}

bool AngelOneSmartAPIProvider::startLiveConnection() {
    std::lock_guard<std::mutex> lock(mtx_);

    if (liveConnection_ && liveConnection_->isRunning()) {
        return true;  // Already running
    }

    if (config_.apiKey.empty() || config_.clientCode.empty()) {
        return false;
    }

    AngelOneLiveCredentials creds;
    creds.apiKey     = config_.apiKey;
    creds.clientCode = config_.clientCode;
    creds.pin        = config_.pin;
    creds.totpSecret = config_.totpSecret;

    liveConnection_ = std::make_unique<AngelOneLiveConnection>();

    // Wire callbacks: live quotes → quoteCallback_
    liveConnection_->setQuoteCallback([this](const NormalizedQuote& q) {
        emitQuote(q);
    });
    liveConnection_->setStatusCallback([this](ProviderStatus st, const std::string& msg) {
        status_ = st;
        emitStatus(st, msg);
    });

    // Populate initial subscriptions from NseInstrumentService
    syncSubscriptionsToLive();

    bool ok = liveConnection_->start(creds);
    if (ok) {
        status_ = ProviderStatus::Connected;
    } else {
        status_ = ProviderStatus::Failed;
        liveConnection_.reset();
    }
    return ok;
}

void AngelOneSmartAPIProvider::stopLiveConnection() {
    std::unique_ptr<AngelOneLiveConnection> conn;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        conn = std::move(liveConnection_);
    }
    if (conn) conn->stop();
}

bool AngelOneSmartAPIProvider::isLiveConnectionActive() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return liveConnection_ && liveConnection_->isRunning();
}

AngelOneLiveConnection::ConnectionTelemetry AngelOneSmartAPIProvider::getLiveTelemetry() const {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!liveConnection_) {
        return {};
    }
    return liveConnection_->getTelemetry();
}

std::string AngelOneSmartAPIProvider::getLiveJwtToken() const {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!liveConnection_) {
        return {};
    }
    return liveConnection_->getJwtToken();
}

void AngelOneSmartAPIProvider::syncSubscriptionsToLive() {
    // mtx_ must be held by caller
    if (!liveConnection_ || !instrumentService_) return;

    if (subscriptions_.empty()) {
        auto active = instrumentService_->getAllActive();
        for (const auto& inst : active) {
            if (inst.isGenuineExchangeInstrument()) {
                subscriptions_.insert(inst.symbol);
            }
        }
    }

    std::vector<AngelOneSubscriptionEntry> entries;
    for (const auto& sym : subscriptions_) {
        // Look up exchange token from NseInstrumentService
        auto rec = instrumentService_->findBySymbol(sym);
        if (rec && rec->isGenuineExchangeInstrument()) {
            AngelOneSubscriptionEntry e;
            e.exchangeToken = rec->exchangeToken;
            e.symbol        = sym;
            e.exchangeType  = (rec->exchange == "BSE") ? 3 : 1;
            e.isIndex       = (rec->sector == "Index");
            entries.push_back(e);
        }
    }
    if (!entries.empty()) {
        liveConnection_->subscribe(entries);
    }
}

} // namespace marketsim::market_data
