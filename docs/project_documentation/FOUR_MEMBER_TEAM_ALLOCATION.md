# MarketSim — Four-Member Vertical-Slice Team Allocation

> **Contribution-History Notice**: This document defines a **proposed responsibility, ownership, and presentation allocation** derived from the current MarketSim repository. It does not claim or fabricate which individual authored historical commits.

---

## 1. Vertical-Slice Ownership Overview

MarketSim is divided into **four end-to-end vertical slices**. Every member owns substantial C++ business logic/algorithms, REST/service integration, database/data-contract integration, React/TypeScript UI, and module-level tests.

| Member | Functional Vertical Slice | Backend Core & Services | Frontend UI & State | Database / Persistence | Testing Focus |
|---|---|---|---|---|---|
| **Member 1** | **Trading Engine, Orders & Authentication** | `execution/*`, `broker/*`, `auth/*`, `orders_handler.h`, `auth_handler.h`, `trades_handler.h`, `order_service.*` | `LoginPage.tsx`, `SetupPage.tsx`, `TradePage.tsx`, `OrdersPage.tsx`, `OrderTicket.tsx`, `OrdersTable.tsx`, `TradesTable.tsx`, `AuthContext.tsx`, `apiClient.ts` | `app_user`, `sessions`, `orders`, `fills`, `id_sequences` | Auth/crypto hardening, matching engine, stop/limit restoration, order APIs |
| **Member 2** | **Portfolio Management, Accounts, Ledger & Database** | `portfolio/*`, `backend/db/*`, `account_service.*`, `ledger_service.*`, `portfolio_service.*`, `engine_restoration.*`, `app_state.*`, `server_main.cpp`, `portfolio_handler.h`, `account_handler.h` | `PortfolioPage.tsx`, `SettingsPage.tsx`, `ProfileSection.tsx`, `TradingPreferencesSection.tsx`, `RecentTransactions.tsx`, `TradingContext.tsx` | `account`, `cash_ledger`, `positions`, `portfolio_snapshots`, SQLite WAL/transactions, migrations `v1->v3` | DB smoke tests, Phase 2B persistence, restart recovery, TCS/portfolio valuation |
| **Member 3** | **Live Market Data, Instruments & Market Infrastructure** | `market/*`, `app/marketseed.*`, `backend/market_data/*` (Angel One, TOTP, binary parser, `QuotePipeline`, `MarketSessionManager`, `WebSocketBroadcaster`), `instrument_service.*`, `market_handler.h` | `DashboardPage.tsx`, `MarketsPage.tsx`, `StockDetailPage.tsx`, `WatchlistsPage.tsx`, `Topbar.tsx`, `Sidebar.tsx`, `IndicesStrip.tsx`, `MarketBreadth.tsx`, `GainersLosers.tsx`, `StockTable.tsx`, `CandlestickChart.tsx`, `WatchlistContext.tsx` | `nse_instruments`, `instruments` (plus local `WatchlistApi` `sessionStore`) | `market_data_tests` (211 checks: binary parser, TOTP, token map, 2026 NSE holidays, WS framing) |
| **Member 4** | **Quantitative Finance, Portfolio Analytics & Simulation** | `analytics/*`, `risk/*`, `simulation/*`, `backtest/*`, `historical/*`, `analytics_handler.h` | `AnalyticsPage.tsx`, `ScenarioLabPage.tsx`, `BacktestingPage.tsx`, `RiskMetricsCards.tsx`, `EfficientFrontierChart.tsx`, `CorrelationHeatmap.tsx`, `RiskPanel.tsx`, `ScenarioForm.tsx`, `ScenarioComparison.tsx`, `BacktestConfigForm.tsx`, `BacktestUnavailableNotice.tsx`, `backtestApi.ts` | Read-only consumer of `portfolio_snapshots` & `positions` via `PortfolioIntelligence` | `analytics_tests` (69 checks: VaR/CVaR, Sharpe/Sortino, Efficient Frontier, Monte Carlo, strict isolation), `phase4tests` |

---

## 2. Detailed Member Specifications

### MEMBER 1 — Trading Engine, Orders & Authentication
1. **Primary Functional Module**: Paper-trading order lifecycle, price-time priority matching, and user authentication/session security.
2. **Exact C++ Files & Classes/Functions**:
   - `execution/order.h/.cpp` (`Order`, `Fill`, `OrderSide`, `OrderType`, `OrderStatus`)
   - `execution/orderbook.h/.cpp` (`OrderBook::add`, `cancel`, `bestBid`, `bestAsk`)
   - `execution/matchingengine.h/.cpp` (`MatchingEngine::submit`, `submitOrder`, `refreshLiquidity`)
   - `execution/executionservice.h/.cpp` (`ExecutionService::placeOrder`, `cancelOrder`, `onMarketPriceUpdate`, `reservedCash`)
   - `broker/broker.h/.cpp` (`Broker::submitOrder`, `cancelOrder`)
   - `trading/trading.h/.cpp` (`TradingService`)
   - `backend/auth/crypto.h/.cpp` (`hashPassword`, `verifyPassword`, `needsRehash`, `sha256Hex`, `generateSessionToken`)
   - `backend/auth/auth_service.h/.cpp` (`AuthService`), `backend/auth/session_middleware.h` (`requireAuth`)
   - `backend/services/order_service.h/.cpp` (`OrderService::persistExecution`, `updateOrderStatus`)
3. **API Handlers / Endpoints**: `auth_handler.h` (`/api/v1/auth/*`), `orders_handler.h` (`/api/v1/orders`, `/api/v1/orders/:id`), `trades_handler.h` (`/api/v1/trades`), `health_handler.h`.
4. **Frontend Files Owned**: `LoginPage.tsx`, `SetupPage.tsx`, `TradePage.tsx`, `OrdersPage.tsx`, `OrderTicket.tsx`, `OrdersTable.tsx`, `TradesTable.tsx`, `AuthContext.tsx`, `ProtectedRoute.tsx`, `apiClient.ts` (`AuthApi` & `OrdersApi` in `services/api.ts`).
5. **Database Tables**: `app_user`, `sessions` (`token_hash` PK), `orders` (`idempotency_key`, `engine_order_id`), `fills`, `id_sequences`.
6. **Key Concepts**: Price-time priority matching, 5-level synthetic liquidity ladder, cash/share reservation, PBKDF2-SHA256 (600k), SHA-256 token hashing, idempotency keys.
7. **Demonstration**: First-time setup/login, placing BUY/SELL MARKET and LIMIT orders, cancelling an open LIMIT order, showing trade fills, explaining why zero orders go to Angel One.
8. **Testing**: `hardening_tests.cpp` (T1–T9, T11–T15), `acceptance_gap_tests.cpp`, `Phase3tests.cpp`, `phase3integrationtests.cpp`, `phase3stoptests.cpp`.
9. **Dependencies**: Calls Member 2's `LedgerService`, `PortfolioService`, and `Transaction` inside `OrderService::persistExecution()`; reads Member 3's `Market` prices and receives `onMarketPriceUpdate()` ticks; validated by Member 4's `RiskManager`.
10. **Deliverables**: End-to-end paper order execution + hardened auth flow + matching/auth tests.
11. **Evaluation Summary**: *"I own user authentication, session security, and the complete paper-trading execution pipeline from React's OrderTicket through the C++ MatchingEngine and atomic DB persistence."*

---

### MEMBER 2 — Portfolio Management, Accounts, Ledger & Database *(Integration Coordinator)*
1. **Primary Functional Module**: Account capital, cash ledger, holdings/positions, average-cost & P&L accounting, SQLite persistence, and application bootstrap/integration coordination.
2. **Exact C++ Files & Classes/Functions**:
   - `portfolio/portfolio.h/.cpp` (`Portfolio`, `Holding`, `Transaction`, `PortfolioAnalyzer`)
   - `backend/db/database.h/.cpp`, `db_config.h/.cpp`, `transaction.h/.cpp`, `schema.h/.cpp`, `id_generator.h/.cpp`
   - `backend/services/account_service.h/.cpp`, `ledger_service.h/.cpp`, `portfolio_service.h/.cpp` (`restorePortfolio`), `engine_restoration.h/.cpp` (`restoreOrders`)
   - `backend/services/app_state.h/.cpp` (`AppState`), `backend/server_main.cpp`, `backend/api/json_utils.h`
3. **API Handlers / Endpoints**: `account_handler.h` (`GET /api/v1/account`), `portfolio_handler.h` (`/api/v1/portfolio/{summary,history,holdings,ledger}`).
4. **Frontend Files Owned**: `PortfolioPage.tsx`, `SettingsPage.tsx`, `ProfileSection.tsx`, `TradingPreferencesSection.tsx`, `ApplicationPreferencesSection.tsx`, `PortfolioChart.tsx`, `MetricCard.tsx`, `RecentTransactions.tsx`, `TradingContext.tsx`, `PreferencesContext.tsx`, `AppShell.tsx`, `App.tsx`, `main.tsx`, `types/index.ts`, `lib/utils.ts`, `lib/csv.ts`, `hooks/useAsync.ts`, `components/ui/*` (`PortfolioApi` in `services/api.ts`).
5. **Database Tables**: `account`, `cash_ledger`, `positions`, `portfolio_snapshots`, SQLite `WAL` / `synchronous=FULL`, `v1->v2->v3` migrations.
6. **Key Concepts**: Integer-paise accounting, weighted average cost, realized vs unrealized P&L, RAII transactions, chronological fill replay on restart.
7. **Demonstration**: Account capital initialization, holdings & P&L consistency (including TCS 10 @ ₹2,458.83 example), cash ledger audit trail, server restart recovery.
8. **Testing**: `db_smoke_tests.cpp` (34 checks), `phase2b_tests.cpp` (73 checks), `hardening_tests.cpp` (T10, T16, T17), `http_api_tests.cpp` (70 checks — Integration Coordinator), `phase5portfoliotests.cpp`.
9. **Dependencies**: Provides `Transaction`, `LedgerService`, `PortfolioService` to Member 1; consumes Member 3's `Market` LTPs for mark-to-market; provides `Portfolio` and `PortfolioIntelligence` snapshots to Member 4.
10. **Deliverables**: ACID SQLite layer, portfolio/ledger engine, restart recovery, and cross-module HTTP integration.
11. **Evaluation Summary**: *"I own the SQLite database architecture, cash ledger, portfolio valuation and P&L engine, restart recovery, and overall backend/frontend integration."*

---

### MEMBER 3 — Live Market Data, Instruments & Market Infrastructure
1. **Primary Functional Module**: Angel One SmartAPI live feed, binary packet parsing, NSE/BSE instrument master, market session/holiday calendar, WebSocket streaming, and market discovery UI.
2. **Exact C++ Files & Classes/Functions**:
   - `market/market.h/.cpp` (`Market`, `Stock`, `Quote`), `market/Marketindex.h/.cpp` (`MarketIndex`), `market/Marketstatistics.h/.cpp`, `market/priceengine.h/.cpp`, `app/marketseed.h/.cpp`
   - `backend/market_data/market_data_provider.h`
   - `backend/market_data/angelone_live_connection.h/.cpp` (`AngelOneLiveConnection`, `totp::generateTotp`, `env::loadCredentials`)
   - `backend/market_data/angel_one_provider.h/.cpp` (`AngelOneSmartAPIProvider`)
   - `backend/market_data/nse_instrument_service.h/.cpp` (`NseInstrumentService`)
   - `backend/market_data/quote_pipeline.h/.cpp` (`QuotePipeline`)
   - `backend/market_data/market_session.h/.cpp` (`MarketSessionManager` + 2026 16-holiday calendar)
   - `backend/market_data/websocket_broadcaster.h/.cpp` (`WebSocketBroadcaster`)
   - `backend/services/instrument_service.h/.cpp`
3. **API Handlers / Endpoints**: `market_handler.h` (`/api/v1/market/{stocks,index,indices,tick,session,mode,live-status}`), `/ws/quotes`.
4. **Frontend Files Owned**: `DashboardPage.tsx`, `MarketsPage.tsx`, `StockDetailPage.tsx`, `WatchlistsPage.tsx`, `Topbar.tsx`, `Sidebar.tsx`, `IndicesStrip.tsx`, `MarketBreadth.tsx`, `GainersLosers.tsx`, `SectorPerformance.tsx`, `SectorPerformanceList.tsx`, `StockTable.tsx`, `WatchlistWidget.tsx`, `CandlestickChart.tsx`, `MarketDataPreferencesSection.tsx`, `WatchlistContext.tsx`, `data/instruments.ts`, `data/mockData.ts`, `data/store.ts` (`MarketApi` & `WatchlistApi` in `services/api.ts`).
5. **Database Tables**: `nse_instruments`, `instruments` (and client-side `sessionStore` for local watchlists).
6. **Key Concepts**: RFC-6238 TOTP, SmartStream binary protocol (51B LTP / 123B Quote), paise-to-INR conversion, drift/staleness filtering, IST session windows, `LIVE` vs `SIMULATED` mode guards.
7. **Demonstration**: Topbar 5-state indicator, `LIVE` vs `SIMULATED` mode separation, 5 NSE/BSE indices + `MarketSim 50` simulated benchmark, market breadth/movers, NSE 2026 holiday calendar.
8. **Testing**: `market_data_tests.cpp` (211 checks), `angelone_auth_test.cpp`.
9. **Dependencies**: Feeds live/synthetic prices to Member 1's `ExecutionService` and Member 2's `Portfolio`; provides live `Market` state to Member 4.
10. **Deliverables**: Complete Angel One SmartAPI adapter, quote pipeline, session calendar, WebSocket broadcaster, and market screens.
11. **Evaluation Summary**: *"I own the Angel One SmartAPI integration, binary packet parser, QuotePipeline, NSE session/holiday calendar, WebSocket broadcaster, and market discovery UI."*

---

### MEMBER 4 — Quantitative Finance, Portfolio Analytics & Simulation
1. **Primary Functional Module**: Risk management, quantitative portfolio analytics, Markowitz optimization, isolated What-If / stress / rebalance / Monte Carlo simulations, and backtesting core.
2. **Exact C++ Files & Classes/Functions**:
   - `risk/riskmanager.h/.cpp` (`RiskManager`, `RiskConfig`, `AccountRisk`)
   - `analytics/PortfolioIntelligence.h/.cpp` (`PortfolioIntelligence`, `AllocationAnalytics`, `ConcentrationMetrics`, `RiskAnalytics`)
   - `simulation/simulation.h/.cpp` (`Scenario`, `BullScenario`, `BearScenario`, `CustomScenario`, `SimulationEngine`)
   - `historical/historicaldata.h/.cpp`, `historical/marketreplay.h/.cpp`
   - `backtest/strategy.h/.cpp`, `backtest/backtestengine.h/.cpp` (`BacktestEngine`)
3. **API Handlers / Endpoints**: `analytics_handler.h` (`/api/v1/analytics/{overview,risk-metrics,allocation,performance,whatif,stress-test,rebalance,montecarlo,correlation,efficient-frontier}`).
4. **Frontend Files Owned**: `AnalyticsPage.tsx`, `ScenarioLabPage.tsx`, `BacktestingPage.tsx`, `RiskMetricsCards.tsx`, `PerformanceStats.tsx`, `ContributionChart.tsx`, `RiskPanel.tsx`, `EfficientFrontierChart.tsx`, `CorrelationHeatmap.tsx`, `ScenarioForm.tsx`, `ScenarioComparison.tsx`, `BacktestConfigForm.tsx`, `BacktestResults.tsx`, `BacktestUnavailableNotice.tsx`, `lib/analytics.ts`, `lib/scenario.ts`, `services/backtestApi.ts` (`AnalyticsApi` in `services/api.ts`).
5. **Database Interaction**: Read-only consumer of `PortfolioIntelligence` snapshots & `Portfolio` positions (never mutates DB state).
6. **Key Concepts**: Log-returns, annualized volatility, Sharpe/Sortino, historical VaR/CVaR (95%/99%), Max Drawdown, HHI concentration, Markowitz 2-asset & Dirichlet N-asset Efficient Frontier, GBM Monte Carlo, stress/rebalance isolation.
7. **Demonstration**: Analytics risk cards & concentration warnings, Efficient Frontier plot, Scenario Lab What-If / Stress / Rebalance / Monte Carlo fan chart, honest explanation of `BacktestEngine` core vs un-wired Web `/api/v1/backtest` and `Correlation` unavailable state.
8. **Testing**: `analytics_tests.cpp` (69 checks), `phase4tests.cpp`.
9. **Dependencies**: Reads Member 2's `Portfolio` & `PortfolioIntelligence` snapshots and Member 3's `Market` prices; `RiskManager` validates Member 1's orders.
10. **Deliverables**: Quantitative analytics endpoints, Scenario Lab UI, Efficient Frontier & Monte Carlo visualizations, and analytics/isolation tests.
11. **Evaluation Summary**: *"I own pre-trade RiskManager, PortfolioIntelligence, all quantitative analytics (VaR/CVaR, Sharpe/Sortino, Efficient Frontier, GBM Monte Carlo), Scenario Lab, and BacktestEngine."*

---

## 3. Comprehensive File Ownership Matrix

> Excluded: `build/`, `frontend/dist/`, `frontend/node_modules/`, `.git/`, `data/`, `.stage5-backup-*`, `*.exe`, `*.db*`, `.env*`, `*.zip`, and third-party vendor internals (`backend/vendor/httplib/httplib.h`, `backend/vendor/sqlite/*`).

| Exact Relative File Path | Primary Owner | Other Contributors | Responsibility / Reason |
|---|---|---|---|
| `execution/order.h`, `execution/order.cpp` | Member 1 | Member 4 | Order/Fill primitives (`RiskRejectedError` extends `OrderRejectedError`) |
| `execution/orderbook.h`, `execution/orderbook.cpp` | Member 1 | — | Price-time priority limit order book |
| `execution/matchingengine.h`, `execution/matchingengine.cpp` | Member 1 | — | Core matching engine & fill generation |
| `execution/executionservice.h`, `execution/executionservice.cpp` | Member 1 | Member 2, 3, 4 | Order lifecycle, stop triggers, calls `RiskManager` & `Portfolio` |
| `broker/broker.h`, `broker/broker.cpp` | Member 1 | Member 4 | Order submission facade (also used by `BacktestEngine`) |
| `trading/trading.h`, `trading/trading.cpp` | Member 1 | — | Core trading helper types |
| `backend/auth/crypto.h`, `backend/auth/crypto.cpp` | Member 1 | — | PBKDF2-SHA256, SHA-256 token hashing, BCrypt CSPRNG |
| `backend/auth/auth_service.h`, `backend/auth/auth_service.cpp` | Member 1 | Member 2 | User creation, login, session validation |
| `backend/auth/session_middleware.h` | Member 1 | Member 2, 4 | Bearer token `requireAuth()` middleware |
| `backend/services/order_service.h`, `backend/services/order_service.cpp` | Member 1 | Member 2 | Atomic `persistExecution()` & order queries |
| `backend/api/v1/auth_handler.h` | Member 1 | — | `/api/v1/auth/*` REST routes |
| `backend/api/v1/orders_handler.h` | Member 1 | — | `/api/v1/orders/*` REST routes |
| `backend/api/v1/trades_handler.h` | Member 1 | — | `/api/v1/trades` REST route |
| `backend/api/health_handler.h` | Member 1 | Member 2 | Health check endpoint |
| `frontend/src/pages/LoginPage.tsx`, `SetupPage.tsx` | Member 1 | — | Authentication & first-launch setup UI |
| `frontend/src/pages/TradePage.tsx`, `OrdersPage.tsx` | Member 1 | Member 3 | Order placement & order/trade history pages |
| `frontend/src/components/trading/OrderTicket.tsx` | Member 1 | — | BUY/SELL MARKET/LIMIT ticket |
| `frontend/src/components/orders/OrdersTable.tsx`, `TradesTable.tsx` | Member 1 | — | Order & fill tables |
| `frontend/src/context/AuthContext.tsx` | Member 1 | — | Frontend authentication context |
| `frontend/src/components/layout/ProtectedRoute.tsx` | Member 1 | — | Route auth guard |
| `frontend/src/lib/apiClient.ts` | Member 1 | Member 2, 3, 4 | Shared `apiFetch` & Bearer token storage |
| `TESTS/acceptance_gap_tests.cpp`, `TESTS/Phase3tests.cpp`, `TESTS/phase3integrationtests.cpp`, `TESTS/phase3stoptests.cpp` | Member 1 | Member 2 | Execution, stop/limit restoration & matching tests |
| `portfolio/portfolio.h`, `portfolio/portfolio.cpp` | Member 2 | Member 1, 4 | Cash, holdings, shorts, transaction history, `PortfolioAnalyzer` |
| `backend/db/database.h`, `database.cpp`, `db_config.h`, `db_config.cpp` | Member 2 | — | SQLite connection, WAL, FULL sync, path resolution |
| `backend/db/transaction.h`, `transaction.cpp`, `id_generator.h`, `id_generator.cpp` | Member 2 | Member 1 | RAII transactions & persistent ID sequences |
| `backend/db/schema.h`, `backend/db/schema.cpp` | Member 2 | Member 1, 3 | Schema `v1->v2->v3` migrations & `nse_instruments` seed |
| `backend/services/account_service.h`, `account_service.cpp` | Member 2 | — | Account creation & retrieval |
| `backend/services/ledger_service.h`, `ledger_service.cpp` | Member 2 | Member 1 | Append-only `cash_ledger` service |
| `backend/services/portfolio_service.h`, `portfolio_service.cpp` | Member 2 | Member 1 | Position persistence & fill-replay recovery |
| `backend/services/engine_restoration.h`, `engine_restoration.cpp` | Member 2 | Member 1 | Open order restoration on restart |
| `backend/services/app_state.h`, `backend/services/app_state.cpp` | Member 2 | Member 1, 3, 4 | Central runtime state & lifecycle coordinator |
| `backend/server_main.cpp`, `backend/api/json_utils.h` | Member 2 | Member 1, 3, 4 | HTTP/WS server bootstrap & JSON helpers |
| `backend/api/v1/account_handler.h`, `portfolio_handler.h` | Member 2 | — | Account & portfolio REST endpoints |
| `cmakelists.txt`, `backend/CMakeLists.txt`, `start-marketsim.ps1`, `.gitignore`, `.env.example` | Member 2 | Member 3 | Build system, launcher & repo config |
| `frontend/package.json`, `vite.config.ts`, `tsconfig.json`, `tailwind.config.ts`, `eslint.config.js`, `index.html`, `src/main.tsx`, `src/App.tsx` | Member 2 | All | Frontend build, routing & provider wiring |
| `frontend/src/types/index.ts`, `src/services/api.ts`, `src/hooks/useAsync.ts`, `src/lib/utils.ts`, `src/lib/csv.ts` | Member 2 | Member 1, 3, 4 | Shared TS types, service layer (`PortfolioApi` owner), utilities |
| `frontend/src/context/TradingContext.tsx`, `PreferencesContext.tsx` | Member 2 | Member 3 | Global trading/WS refresh loop & preferences |
| `frontend/src/pages/PortfolioPage.tsx`, `SettingsPage.tsx`, `PlaceholderPage.tsx` | Member 2 | — | Portfolio & settings screens |
| `frontend/src/components/layout/AppShell.tsx`, `navItems.ts` | Member 2 | — | App shell & navigation items |
| `frontend/src/components/dashboard/MetricCard.tsx`, `PortfolioChart.tsx`, `RecentTransactions.tsx` | Member 2 | Member 3 | Portfolio KPI cards, equity curve, recent trades |
| `frontend/src/components/settings/*`, `frontend/src/components/ui/*` | Member 2 | All | Settings sections & Radix UI primitives |
| `TESTS/db_smoke_tests.cpp`, `TESTS/phase2b_tests.cpp`, `TESTS/hardening_tests.cpp`, `TESTS/http_api_tests.cpp`, `TESTS/phase5portfoliotests.cpp` | Member 2 | Member 1, 3 | DB, persistence, hardening & end-to-end HTTP integration tests |
| `market/market.h/.cpp`, `Marketindex.h/.cpp`, `Marketstatistics.h/.cpp`, `priceengine.h/.cpp`, `app/marketseed.h/.cpp` | Member 3 | Member 2, 4 | Core market universe, `MarketSim 50`, price engine |
| `backend/market_data/*` (`market_data_provider.h`, `angelone_live_connection.*`, `angel_one_provider.*`, `nse_instrument_service.*`, `quote_pipeline.*`, `market_session.*`, `websocket_broadcaster.*`) | Member 3 | Member 1, 2 | Angel One SmartAPI, binary parser, TOTP, pipeline, NSE calendar, WS broadcaster |
| `backend/services/instrument_service.h/.cpp` | Member 3 | Member 2 | DB `instruments` table sync |
| `backend/api/v1/market_handler.h` | Member 3 | — | `/api/v1/market/*` REST routes |
| `frontend/src/pages/DashboardPage.tsx`, `MarketsPage.tsx`, `StockDetailPage.tsx`, `WatchlistsPage.tsx` | Member 3 | Member 2 | Market discovery, dashboard & watchlists |
| `frontend/src/components/layout/Topbar.tsx`, `Sidebar.tsx` | Member 3 | Member 2 | 5-state live status pill & trading/data mode indicator |
| `frontend/src/components/dashboard/IndicesStrip.tsx`, `MarketBreadth.tsx`, `GainersLosers.tsx`, `SectorPerformance.tsx`, `WatchlistWidget.tsx` | Member 3 | Member 2 | Index strip, breadth, movers, sector widgets |
| `frontend/src/components/markets/*`, `frontend/src/components/charts/CandlestickChart.tsx` | Member 3 | — | Market tables & candlestick chart |
| `frontend/src/context/WatchlistContext.tsx`, `frontend/src/data/*` (`instruments.ts`, `mockData.ts`, `store.ts`) | Member 3 | Member 2 | Local watchlists & `SYNTHETIC` mode fallback store |
| `TESTS/market_data_tests.cpp`, `TESTS/angelone_auth_test.cpp` | Member 3 | — | Live feed, parser, session & holiday tests |
| `risk/riskmanager.h`, `risk/riskmanager.cpp` | Member 4 | Member 1 | Pre-trade validation, margin & liquidation sizing |
| `analytics/PortfolioIntelligence.h`, `analytics/PortfolioIntelligence.cpp` | Member 4 | Member 2 | Read-only portfolio analytics & snapshot history |
| `simulation/simulation.h`, `simulation/simulation.cpp` | Member 4 | — | Polymorphic read-only scenario engine |
| `historical/historicaldata.*`, `historical/marketreplay.*` | Member 4 | — | Historical OHLCV dataset & replay clock |
| `backtest/strategy.*`, `backtest/backtestengine.*` | Member 4 | Member 1 | Strategy definitions & isolated `BacktestEngine` |
| `backend/api/v1/analytics_handler.h` | Member 4 | Member 2 | `/api/v1/analytics/*` REST routes & quantitative math |
| `frontend/src/pages/AnalyticsPage.tsx`, `ScenarioLabPage.tsx`, `BacktestingPage.tsx` | Member 4 | — | Analytics, Scenario Lab & Backtesting pages |
| `frontend/src/components/analytics/*`, `scenario/*`, `backtesting/*` | Member 4 | — | Frontier, correlation, risk, scenario & backtest UI |
| `frontend/src/lib/analytics.ts`, `lib/scenario.ts`, `services/backtestApi.ts` | Member 4 | Member 2 | Client analytics helpers & backtest API adapter |
| `TESTS/analytics_tests.cpp`, `TESTS/phase4tests.cpp` | Member 4 | — | Analytics, optimization, isolation & backtest tests |
| `main.cpp`, `UI/menu.*`, `GUI/*`, legacy root `*.md` docs | Shared / Legacy | All | Legacy console & Qt 6 targets; maintained for reference |

---

## 4. Workload Balancing and Fairness

Scale: **1 (Low)** to **5 (Very High)**.

| Member | Functional Module | C++ / Algorithm Workload | Frontend Workload | API / DB Integration | Testing Workload | Integration Complexity | Overall Complexity |
|---|---|---|---|---|---|---|---|
| **Member 1** | Trading Engine, Orders & Auth | **4 / 5** (OrderBook, MatchingEngine, Stop triggers, PBKDF2/SHA-256) | **3 / 5** (Login, Setup, Trade, Orders, AuthContext) | **4 / 5** (Atomic `persistExecution`, `requireAuth`) | **4 / 5** (Hardening, acceptance gap, matching) | **4 / 5** (Touches Risk, Market, Ledger, Positions) | **High (3.8 / 5)** |
| **Member 2** | Portfolio, Accounts, Ledger & DB | **3 / 5** (Portfolio accounting, fill replay, restoration) | **3 / 5** (Portfolio, Settings, AppShell, shared API/types) | **5 / 5** (SQLite schema, WAL, migrations, `AppState`) | **5 / 5** (`db_smoke`, `phase2b`, `http_api_tests` coordinator) | **5 / 5** (Integration coordinator across all 4 slices) | **High (4.2 / 5)** |
| **Member 3** | Live Market Data & Infrastructure | **5 / 5** (WinHTTP WSS, 51B/123B binary parser, TOTP, `QuotePipeline`, NSE calendar) | **4 / 5** (Dashboard, Markets, StockDetail, Watchlists, Topbar/Sidebar) | **3 / 5** (`nse_instruments`, `/ws/quotes`, `market_handler.h`) | **4 / 5** (`market_data_tests`: 211 checks) | **3 / 5** (Pushes quotes into Market/Execution/UI) | **High (3.8 / 5)** |
| **Member 4** | Quantitative Finance & Simulation | **5 / 5** (VaR/CVaR, Sharpe/Sortino, Markowitz, GBM Monte Carlo, RiskManager, BacktestEngine) | **4 / 5** (Analytics, Scenario Lab, Backtesting, ECharts) | **2 / 5** (Read-only `analytics_handler.h`, no DB writes) | **3 / 5** (`analytics_tests`, `phase4tests`) | **3 / 5** (Reads Portfolio/Market; validates Member 1 orders) | **High (3.4 / 5)** |

### Basis & Fairness Analysis
- **Why it is balanced**: Member 3 and Member 4 carry the highest pure C++/algorithmic complexity (binary WebSocket + TOTP vs. Markowitz/GBM/Risk/Backtest). Member 2 balances lighter algorithm complexity with ownership of the SQLite schema, migrations, restart restoration, and integration coordination (`http_api_tests`). Member 1 balances execution + cryptography + frontend auth/order flows.
- **Rebalancing applied**: `DashboardPage` / `MarketsPage` / `WatchlistsPage` sit with Member 3 (live market consumer) while `PortfolioPage` / `SettingsPage` / shared `AppShell` sit with Member 2, and `AnalyticsPage` / `ScenarioLabPage` / `BacktestingPage` sit with Member 4—preventing any single member from owning all frontend or all testing work.

---

## 5. Integration Strategy

```mermaid
flowchart LR
    M3["Member 3: Market Data\n(Market, QuotePipeline, WS)"] -->|Live/Synthetic Prices| M1["Member 1: Trading & Auth\n(Broker, MatchingEngine)"]
    M3 -->|LTPs| M2["Member 2: Portfolio & DB\n(AppState, SQLite, Coordinator)"]
    M4["Member 4: Risk & Analytics\n(RiskManager Validate)"] -->|Pre-Trade Check| M1
    M1 -->|Atomic Fills| M2
    M2 -->|Portfolio & Snapshots| M4
```

### Coordination Rules
1. **Shared Contracts**: Changes to `frontend/src/types/index.ts`, `backend/api/json_utils.h`, `backend/services/app_state.h`, or `backend/db/schema.cpp` require agreement from affected owners, coordinated by **Member 2**.
2. **Branch & Merge**: Feature branches (`feat/m1-trading-auth`, `feat/m2-portfolio-db`, `feat/m3-market-data`, `feat/m4-analytics-sim`) merge into `main` in dependency order: **M2 (DB/AppState) -> M3 (Market) -> M1 (Trading/Auth) -> M4 (Analytics/Simulation)**.
3. **Gate Before Merge**: Each slice must pass its unit suite (`phase2b_tests`, `market_data_tests`, `analytics_tests`, `acceptance_gap_tests`) locally; post-merge integration is verified via `http_api_tests.exe` and `npm --prefix frontend run build`.

---

## 6. Presentation & Viva Preparation

### Combined 15–20 Minute Presentation Order
1. **Member 2 (3–4 min)** — Introduces MarketSim, overall architecture (`AppState`, SQLite `WAL` DB, REST/WS boundary).
2. **Member 3 (4 min)** — Demonstrates live vs `SIMULATED` data flow, Angel One SmartAPI binary parsing, 2026 NSE holiday calendar, and Dashboard/Markets UI.
3. **Member 1 (4 min)** — Demonstrates setup/login (PBKDF2/SHA-256), placing & cancelling paper orders on `TradePage` / `OrdersPage`, and local `MatchingEngine` execution.
4. **Member 2 (3 min)** — Demonstrates `PortfolioPage` valuation (TCS example), cash ledger, and server restart recovery.
5. **Member 4 (4 min)** — Demonstrates `AnalyticsPage` (VaR/CVaR, Efficient Frontier) and `ScenarioLabPage` (What-If, Stress, Monte Carlo) + `BacktestEngine` isolation.

### Individual Outlines & 5 Viva Questions per Member

#### Member 1 — Trading, Orders & Auth
- **Outline**: Auth security (`crypto.cpp`) -> `OrderTicket` -> `Broker` -> `RiskManager` -> `MatchingEngine`/`OrderBook` -> atomic `OrderService::persistExecution()`.
- **Viva Q&A**:
  1. *How are passwords and session tokens stored?* Passwords use PBKDF2-SHA256 with `600,000` iterations and 16-byte random salts; only `SHA-256(token)` is stored in `sessions` (never raw tokens).
  2. *How does `MatchingEngine` handle `MARKET` vs `LIMIT` orders?* Both match by price-time priority against `OrderBook` at resting prices; unfilled `MARKET` remainders cancel immediately, while unfilled `LIMIT` remainders rest in the book.
  3. *What happens if a client retries `POST /api/v1/orders`?* `idempotency_key` has a `UNIQUE` constraint in `orders`, returning `409 duplicate_order` instead of double-executing.
  4. *How are `STOP` orders triggered?* `ExecutionService` holds `STOP` / `STOP_LIMIT` orders outside the book and activates them in `onMarketPriceUpdate()` when `Market` crosses `triggerPrice`.
  5. *Does MarketSim send orders to Angel One?* No. Angel One is strictly read-only market data; all orders execute locally.

#### Member 2 — Portfolio, Accounts, Ledger & DB
- **Outline**: SQLite `WAL`/`FULL` config -> `v1->v3` schema & paise precision -> `Portfolio` & `PortfolioAnalyzer` -> fill-replay recovery.
- **Viva Q&A**:
  1. *Why store money as `INTEGER` paise?* Avoids floating-point rounding drift in ledgers and balances (`1 INR = 100 paise`).
  2. *How does MarketSim prevent partial DB writes on crash?* `OrderService::persistExecution()` wraps order, fills, ledger, and position updates in one RAII `db::Transaction` (`BEGIN IMMEDIATE` + auto-`ROLLBACK`).
  3. *How is portfolio state restored on restart?* `PortfolioService::restorePortfolio()` replays every row in `fills` chronologically, and `EngineRestoration` restores active `LIMIT`/`STOP` orders.
  4. *How is unrealized P&L computed?* `market_value - invested_cost`, where `invested_cost = SUM(quantity * avgEntryPrice)` (e.g., 10 TCS @ ₹2,458.83 = ₹24,588.30; at ₹2,455.40 = -₹34.30).
  5. *What is the difference between `cashBalance` and `reservedCash`?* `cashBalance` is unreserved cash available for new orders; `reservedCash` is locked by open BUY limit orders.

#### Member 3 — Live Market Data & Infrastructure
- **Outline**: `.env` + TOTP -> Angel One REST + `wss://` -> 51B/123B binary parser -> `QuotePipeline` -> `WebSocketBroadcaster` -> React `Topbar`/`Dashboard`/`Markets`.
- **Viva Q&A**:
  1. *What is the difference between `ANGELONE_TOTP_SECRET` and the 6-digit TOTP?* `ANGELONE_TOTP_SECRET` is the static Base32 seed; `totp::generateTotp()` hashes it with the 30-second time step via HMAC-SHA1 to produce the rotating 6-digit code.
  2. *Describe the SmartStream binary packet sizes.* 51-byte common header (LTP mode: 1B mode, 1B exchange, 25B token, 8B seq, 8B timestamp, 8B LTP int64 paise) and 123-byte Quote mode (adds LTQ, ATP, volume, buy/sell qty, OHLC).
  3. *How are indices subscribed?* Explicitly by exchange token and type (`99926000`–`99926011` on NSE type `1`, `99919000` SENSEX on BSE type `3`) and routed to `QuotePipeline::liveIndices_`.
  4. *Why separate WebSocket connection from market session?* Being connected outside `09:15–15:30 IST` or on a 2026 NSE holiday (16 configured dates) means `LIVE — AWAITING MARKET DATA`, not disconnected and not open.
  5. *What happens to `getOhlc()` in `LIVE` mode?* It returns `[]` and `StockDetailPage` shows an unavailable notice rather than displaying synthetic mock candles.

#### Member 4 — Quantitative Finance, Analytics & Simulation
- **Outline**: `RiskManager` pre-trade gate -> `PortfolioIntelligence` -> VaR/CVaR/Sharpe/Sortino -> Markowitz Efficient Frontier -> Scenario Lab & `BacktestEngine`.
- **Viva Q&A**:
  1. *Why do risk metrics require 10 snapshots?* `computeRiskMetrics()` differences equity snapshots into daily log-returns; fewer than 10 points (`< 9` returns) is statistically insufficient.
  2. *How do VaR and CVaR differ?* Historical `VaR_95` is the 5th-percentile loss threshold; `CVaR_95` is the average loss across all days worse than that threshold.
  3. *How is Efficient Frontier computed for >2 assets?* 3,000 Dirichlet/simplex random weight portfolios (plus single-asset corners) are evaluated and binned by return to trace the minimum-volatility envelope.
  4. *How does Scenario Lab guarantee zero mutation of real state?* `computeWhatIf`, `computeStressTest`, `computeRebalance`, and `computeMonteCarlo` clone holdings/cash or read `const` `PortfolioIntelligence` history—never touching `Portfolio` or SQLite.
  5. *What is the current status of Backtesting?* `BacktestEngine` is complete in C++ (`marketsim_core` + Qt6 GUI + `phase4tests`), while the Web REST route `/api/v1/backtest` is not wired in `server_main.cpp` so the React page displays an explicit unavailable notice.
