#pragma once
// backend/services/app_state.h
//
// Encapsulates the entire runtime state of the MarketSim backend:
// - Database connection
// - Single user and account identification
// - In-memory market, portfolio, matching engine, and broker
// - Persistence and domain services
// - Mutex synchronization for multi-threaded HTTP requests

#include "../db/database.h"
#include "../auth/auth_service.h"
#include "account_service.h"
#include "ledger_service.h"
#include "order_service.h"
#include "portfolio_service.h"
#include "instrument_service.h"
#include "engine_restoration.h"

#include "../market_data/market_session.h"
#include "../market_data/quote_pipeline.h"
#include "../market_data/nse_instrument_service.h"
#include "../market_data/angel_one_provider.h"
#include "../market_data/websocket_broadcaster.h"

#include "../../Market/Market.h"
#include "../../Market/MarketIndex.h"
#include "../../Portfolio/Portfolio.h"
#include "../../Execution/ExecutionService.h"
#include "../../Broker/Broker.h"
#include "../../Analytics/PortfolioIntelligence.h"

#include <memory>
#include <mutex>
#include <set>
#include <string>

namespace marketsim {

enum class MarketDataMode {
    SYNTHETIC,
    LIVE,
    HISTORICAL
};

inline std::string marketDataModeToString(MarketDataMode mode) {
    switch (mode) {
        case MarketDataMode::SYNTHETIC: return "SYNTHETIC";
        case MarketDataMode::LIVE: return "LIVE";
        case MarketDataMode::HISTORICAL: return "HISTORICAL";
        default: return "SYNTHETIC";
    }
}

class AppState {
public:
    AppState();
    ~AppState();

    // Non-copyable
    AppState(const AppState&) = delete;
    AppState& operator=(const AppState&) = delete;

    /// Initialize the backend: open DB, run migrations, seed market.
    /// If user and account exist, loads and reconstructs the portfolio & broker.
    void initialize(const std::string& dbPath = "");

    /// Checks if account setup has been completed.
    bool isSetupComplete();

    /// Reconciles in-memory portfolio and engine state from durable DB records.
    void reloadPortfolio();

    /// Performs the first-time setup: user + account + initial capital.
    void setupAccount(const std::string& username,
                      const std::string& email,
                      const std::string& password,
                      int64_t initialCapitalPaise);

    // Thread safety mutex
    std::mutex& getMutex() { return mtx_; }

    // Database & Services
    db::Database& getDb() { return db_; }
    auth::AuthService& getAuth() { return authSvc_; }
    services::AccountService& getAccountService() { return accountSvc_; }
    services::LedgerService& getLedgerService() { return ledgerSvc_; }
    services::OrderService& getOrderService() { return orderSvc_; }
    services::PortfolioService& getPortfolioService() { return portfolioSvc_; }
    services::InstrumentService& getInstrumentService() { return instrumentSvc_; }

    // Engine Components
    market::Market* getMarket() { return market_.get(); }
    market::MarketIndex* getMarketIndex() { return marketIndex_.get(); }
    portfolio::Portfolio* getPortfolio() { return portfolio_.get(); }
    execution::ExecutionService* getExecutionService() { return executionService_.get(); }
    broker::Broker* getBroker() { return broker_.get(); }
    analytics::PortfolioIntelligence* getPortfolioIntelligence() { return portfolioIntel_.get(); }

    /// Market Data Components & Mode
    MarketDataMode getDataMode() const { return dataMode_; }
    void setDataMode(MarketDataMode mode) { dataMode_ = mode; }
    bool isLiveEligibleSymbol(const std::string& symbol) const;

    const market_data::MarketSessionManager& getSessionManager() const { return sessionMgr_; }
    market_data::MarketSessionManager& getSessionManager() { return sessionMgr_; }
    const market_data::QuotePipeline& getQuotePipeline() const { return quotePipeline_; }
    market_data::QuotePipeline& getQuotePipeline() { return quotePipeline_; }
    const market_data::NseInstrumentService& getNseInstrumentService() const { return nseInstrumentSvc_; }
    market_data::NseInstrumentService& getNseInstrumentService() { return nseInstrumentSvc_; }
    const market_data::WebSocketBroadcaster& getWebSocketBroadcaster() const { return broadcaster_; }
    market_data::WebSocketBroadcaster& getWebSocketBroadcaster() { return broadcaster_; }
    const market_data::AngelOneSmartAPIProvider* getAngelOneProvider() const { return angelOneProvider_.get(); }
    market_data::AngelOneSmartAPIProvider* getAngelOneProvider() { return angelOneProvider_.get(); }

    int64_t getUserId() const { return userId_; }
    int64_t getAccountId() const { return accountId_; }

private:
    void setupEngine(double startingCashInr);

    std::mutex mtx_;

    db::Database db_;

    int64_t userId_{-1};
    int64_t accountId_{-1};

    auth::AuthService authSvc_;
    services::AccountService accountSvc_;
    services::LedgerService ledgerSvc_;
    services::OrderService orderSvc_;
    services::PortfolioService portfolioSvc_;
    services::InstrumentService instrumentSvc_;

    MarketDataMode dataMode_{MarketDataMode::SYNTHETIC};
    std::set<std::string> liveEligibleSymbols_;
    market_data::MarketSessionManager sessionMgr_;
    market_data::QuotePipeline quotePipeline_;
    market_data::NseInstrumentService nseInstrumentSvc_;
    market_data::WebSocketBroadcaster broadcaster_;
    std::unique_ptr<market_data::AngelOneSmartAPIProvider> angelOneProvider_;

    std::unique_ptr<market::Market> market_;
    std::unique_ptr<market::MarketIndex> marketIndex_;
    std::unique_ptr<portfolio::Portfolio> portfolio_;
    std::unique_ptr<execution::ExecutionService> executionService_;
    std::unique_ptr<broker::Broker> broker_;
    std::unique_ptr<analytics::PortfolioIntelligence> portfolioIntel_;
};

} // namespace marketsim
