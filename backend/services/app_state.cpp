// backend/services/app_state.cpp

#include "app_state.h"
#include "engine_restoration.h"
#include "../db/schema.h"
#include "../db/id_generator.h"
#include "../market_data/historical_candle_service.h"
#include "../../app/marketseed.h"

#include <iostream>

namespace marketsim {

AppState::AppState() = default;
AppState::~AppState() = default;

void AppState::initialize(const std::string& dbPath) {
    std::lock_guard<std::mutex> lock(mtx_);

    // 1. Open Database
    if (!dbPath.empty()) {
        db_.open(dbPath);
    } else {
        db_.open();
    }
    nseInstrumentSvc_.setDatabase(&db_);

    // 2. Run migrations (v1 -> v2 -> v3)
    db::Schema::applyMigrations(db_);

    // 3. Initialize market data (fictional seeded market)
    market_ = std::make_unique<market::Market>(app::createSeededMarket());
    marketIndex_ = std::make_unique<market::MarketIndex>(app::createMarketIndex(*market_));

    // Register all market stocks into instruments table
    for (const auto& [sym, stock] : market_->allStocks()) {
        instrumentSvc_.ensureInstrument(
            db_,
            stock.symbol(),
            stock.name(),
            market::sectorToString(stock.sector()),
            "NSE"
        );
    }

    // 3b. Register all active NSE instruments from nse_instruments table into market_ and instrumentSvc_
    liveEligibleSymbols_.clear();
    auto activeNse = nseInstrumentSvc_.getAllActive();
    std::vector<std::string> nseSymbols;
    for (const auto& inst : activeNse) {
        if (inst.isGenuineExchangeInstrument()) {
            nseSymbols.push_back(inst.symbol);
        }
        if (inst.sector != "Index" && inst.isGenuineExchangeInstrument()) {
            liveEligibleSymbols_.insert(inst.symbol);
            if (!market_->exists(inst.symbol)) {
                market::Sector sec = market::Sector::Technology;
                if (inst.sector == "Energy") sec = market::Sector::Energy;
                else if (inst.sector == "Finance") sec = market::Sector::Finance;
                else if (inst.sector == "Healthcare") sec = market::Sector::Healthcare;
                else if (inst.sector == "Consumer") sec = market::Sector::Consumer;
                else if (inst.sector == "Industrial") sec = market::Sector::Industrial;
                else if (inst.sector == "Telecom") sec = market::Sector::Telecom;
                else if (inst.sector == "Materials") sec = market::Sector::Materials;
                else if (inst.sector == "Utilities") sec = market::Sector::Utilities;

                market_->addStock(market::Stock(inst.symbol, inst.instrumentName, sec, 0.0));
            }
            instrumentSvc_.ensureInstrument(
                db_,
                inst.symbol,
                inst.instrumentName,
                inst.sector,
                inst.exchange
            );
        }
    }

    // 3c. Wire Quote Pipeline, WebSocket Broadcaster, and Angel One Provider
    quotePipeline_.addBroadcastListener([this](const market_data::NormalizedQuote& q) {
        broadcaster_.broadcastQuote(q);
    });

    angelOneProvider_ = std::make_unique<market_data::AngelOneSmartAPIProvider>(&nseInstrumentSvc_);
    angelOneProvider_->setQuoteCallback([this](const market_data::NormalizedQuote& q) {
        std::lock_guard<std::mutex> cbLock(mtx_);
        bool accepted = quotePipeline_.processQuote(q, market_.get(), marketIndex_.get(), executionService_.get());
        if (accepted && !q.isIndex && market_ && db_.isOpen()) {
            market::OhlcBar completed{};
            if (market_->popCompletedLiveCandle(q.symbol, completed)) {
                market_data::CandleBar cbar;
                cbar.timestamp = static_cast<int64_t>(completed.timestamp);
                cbar.open = completed.open;
                cbar.high = completed.high;
                cbar.low = completed.low;
                cbar.close = completed.close;
                cbar.volume = completed.volume;
                cbar.source = "ANGEL_ONE_LIVE_AGG";
                market_data::HistoricalCandleService::upsertCandle(
                    db_, q.symbol, q.exchange, "ONE_MINUTE", cbar, "ANGEL_ONE_LIVE_AGG");
            }
        }
    });

    if (!nseSymbols.empty()) {
        angelOneProvider_->subscribe(nseSymbols);
    }

    // 3d. Attempt to load credentials from environment and start live connection.
    //     This is a no-op if the env vars are not set.
    if (angelOneProvider_->tryStartFromEnv()) {
        dataMode_ = MarketDataMode::LIVE;
        std::cout << "[AppState] Angel One credentials found. Subscribed to "
                  << nseSymbols.size() << " NSE instruments. Starting LIVE market data stream.\n";
    } else {
        std::cout << "[AppState] Angel One credentials not set. Running in SYNTHETIC mode.\n"
                  << "[AppState] Set ANGELONE_API_KEY, ANGELONE_CLIENT_CODE, ANGELONE_PIN,\n"
                  << "[AppState] and ANGELONE_TOTP_SECRET to enable live NSE data.\n";
    }

    // 4. Check if account already exists
    if (authSvc_.isSetupComplete(db_)) {
        userId_ = 1;
        auto acc = accountSvc_.getAccount(db_, userId_);
        if (acc) {
            accountId_ = acc->id;
            double startingCashInr = static_cast<double>(acc->initialCapitalPaise) / 100.0;
            setupEngine(startingCashInr);

            // 5. Reconstruct portfolio holdings and cash by replaying fills
            portfolioSvc_.restorePortfolio(db_, accountId_, *portfolio_);
            if (portfolioIntel_) portfolioIntel_->recordSnapshot();

            std::cout << "[AppState] Restored existing account (ID " << accountId_
                      << "), Cash: INR " << portfolio_->cash()
                      << ", Positions: " << portfolio_->positions().size() << "\n";

            // 6. Restore open orders into the engine
            services::EngineRestoration restoration;
            int restoredCount = restoration.restoreOrders(db_, accountId_, *executionService_);
            if (restoredCount > 0)
                std::cout << "[AppState] Restored " << restoredCount << " open order(s).\n";
        }
    }
}

bool AppState::isSetupComplete() {
    std::lock_guard<std::mutex> lock(mtx_);
    return authSvc_.isSetupComplete(db_);
}

bool AppState::isLiveEligibleSymbol(const std::string& symbol) const {
    return liveEligibleSymbols_.find(symbol) != liveEligibleSymbols_.end();
}

void AppState::reloadPortfolio() {
    std::lock_guard<std::mutex> lock(mtx_);
    if (!db_.isOpen() || userId_ < 0) return;
    auto acc = accountSvc_.getAccount(db_, userId_);
    if (!acc) return;
    double startingCashInr = static_cast<double>(acc->initialCapitalPaise) / 100.0;
    setupEngine(startingCashInr);
    portfolioSvc_.restorePortfolio(db_, accountId_, *portfolio_);
    if (portfolioIntel_) portfolioIntel_->recordSnapshot();
    services::EngineRestoration restoration;
    restoration.restoreOrders(db_, accountId_, *executionService_);
}

void AppState::setupAccount(const std::string& username,
                            const std::string& email,
                            const std::string& password,
                            int64_t initialCapitalPaise) {
    std::lock_guard<std::mutex> lock(mtx_);

    auto user = authSvc_.createUser(db_, username, email, password);
    userId_ = user.id;

    auto acc = accountSvc_.createAccount(db_, userId_, initialCapitalPaise, username + "'s Portfolio");
    accountId_ = acc.id;

    double startingCashInr = static_cast<double>(initialCapitalPaise) / 100.0;
    setupEngine(startingCashInr);

    std::cout << "[AppState] Initialized new account (ID " << accountId_
              << ") with initial capital INR " << startingCashInr << "\n";
}

void AppState::setupEngine(double startingCashInr) {
    execution::OrderId startOrderId = 1;
    unsigned long long startFillId = 1;
    if (db_.isOpen()) {
        int64_t nextOrd = db::IdGenerator::peekNextOrderId(db_);
        int64_t nextFill = db::IdGenerator::peekNextFillId(db_);
        if (nextOrd > 1) startOrderId = static_cast<execution::OrderId>(nextOrd);
        if (nextFill > 1) startFillId = static_cast<unsigned long long>(nextFill);
    }
    portfolio_ = std::make_unique<portfolio::Portfolio>(startingCashInr);
    executionService_ = std::make_unique<execution::ExecutionService>(
        *market_, *portfolio_, execution::LiquidityConfig(), risk::RiskConfig(),
        startOrderId, startFillId);
    broker_ = std::make_unique<broker::Broker>(*executionService_);
    portfolioIntel_ = std::make_unique<analytics::PortfolioIntelligence>(
        *market_, *portfolio_, executionService_->riskManager(), startingCashInr);
    portfolioIntel_->recordSnapshot();
}

} // namespace marketsim
