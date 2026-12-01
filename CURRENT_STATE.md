# MarketSim — Current State

**Prepared:** 10 November 2026  
**Evidence basis:** Inspection of the supplied `MARKET_SIM(2).zip` archive, its C++ source, CMake file, test source files and archived Git metadata.  
**Important:** This is the state of the supplied archive snapshot. It may differ from the latest local `MARKET_SIM` workspace currently open in Antigravity. Antigravity must check the local workspace before acting.

## 1. Executive summary

The supplied snapshot is not merely the original console assignment. It contains a C++17 core, a Qt 6 Widgets desktop GUI, a broker/execution architecture, an order book and matching engine, risk/margin/short-position support, historical replay, backtesting and portfolio intelligence.

However, the application still starts from in-memory objects, uses a synthetic market generator by default, and exposes a manual market-tick control in the Qt GUI. No application login, SQLite/PostgreSQL database, persistent account/transaction storage, external market-data adapter or C++ HTTP backend was found in the supplied source tree.

## 2. Evidence labels used in this document

- **Present in source:** The relevant source files/classes exist in the archive and support the stated responsibility.
- **Documented claim:** A project note describes it, but the current runtime behaviour has not been independently executed in this preparation.
- **Not found in snapshot:** No corresponding implementation was found in the supplied source tree. Verify the live workspace before treating this as definitive.
- **Not verified:** Tests/build/runtime were not executed in this environment.

## 3. Repository and Git snapshot

The supplied archive includes Git metadata. Its recorded branch/status at inspection was:

- Branch: `main`.
- `main` was shown tracking `origin/main`.
- Recorded HEAD: `27e3665` — `Complete MarketSim Qt platform integration`.
- Recorded commit date: 4 October 2026, 22:29:54 +0530.
- The archived working tree contained **74 modified tracked files** and **one untracked top-level entry, `ProjectContext/`**.

This is a potentially important dirty working tree. It is an observation about the uploaded ZIP, not a claim about the current local Antigravity workspace. Do not run `git reset --hard`, `git clean`, force-checkout, or blanket staging/committing commands. First inspect the actual local `git status`, preserve a backup and inspect changes before creating a baseline commit or branch.

## 4. Source layout observed in the archive

```text
MARKET_SIM/
├── market/                 # Market, instruments, quotes, clock, price engine, index/statistics
├── trading/                # Basic Order / BuyOrder / SellOrder abstractions
├── portfolio/              # Cash, holdings/positions, transactions and P&L
├── execution/              # Orders, OrderBook, MatchingEngine, ExecutionService, fills
├── broker/                 # Broker facade
├── risk/                   # RiskManager, margin and risk checks
├── analytics/              # PortfolioIntelligence and analytics structures
├── historical/             # OHLCV data, CSV load/save, MarketReplay
├── backtest/               # Strategy interface and BacktestEngine
├── simulation/             # BullScenario, BearScenario, CustomScenario
├── app/                    # Market and index seeding
├── UI/                     # Console menu
├── GUI/                    # Qt 6 Widgets pages and AppContext
├── TESTS/                  # Phase 3, Phase 4 and Phase 5 test sources
├── ProjectContext/         # Duplicate/older-looking source tree; untracked in archive Git status
├── main.cpp
├── cmakelists.txt
├── README.md
├── CURRENT_STATE.md
├── PROJECT_CONTEXT.md
└── PHASE_HISTORY.md
```

The root build file in the archive is named `cmakelists.txt` with lowercase initial letter. CMake's conventional filename is `CMakeLists.txt`. Windows is generally case-insensitive, but a case-sensitive environment/CI may not find the lowercase name. Treat this as a small build-portability issue to verify and correct as a separate change.

The build directory and compiled executables are included in the archive. They are generated artifacts, not reliable proof that the present source tree builds. The `.gitignore` already ignores `build/`, but it does not yet include all planned web, database and secret-file patterns.

## 5. Existing implementation found in source

### 5.1 Market

Present in source:

- `Market`, `MarketClock`, `Instrument`, `Quote`, `Stock` and `PriceHistory`.
- `PriceEngine` and `Market::tick()` for generated market movement.
- OHLC history, volume and turnover structures.
- `MarketIndex` and `MarketStatistics`.
- Seeded fictional instruments and a MarketSim 50 basket through `app/marketseed.*`.

The current market generator is synthetic. No Upstox, Angel One, NSE or BSE adapter was found.

### 5.2 Trading and execution

The current-state notes and source tree describe/support:

- Market, limit, stop, stop-loss, take-profit and stop-limit order types.
- Order IDs, lifecycle/status, cancellation and pending triggers.
- Per-symbol order books, bid/ask sides, multiple price levels, price-time priority and FIFO within price levels.
- Best bid/ask and market-depth views.
- Matching, resting-order-price execution, multi-level execution and partial fills.
- Self-trade prevention and a market-maker liquidity/refresh model.
- Fill/trade history.
- `ExecutionService` for validation, reservations, trigger processing, fill settlement, margin enforcement and forced liquidation.
- `Broker` as a facade over the execution path.

The matching engine does not own portfolio accounting. Preserve this separation.

### 5.3 Risk, margin and short positions

The supplied `CURRENT_STATE.md` and source identify:

- Buying-power and order/position quantity controls.
- Maximum gross exposure.
- Configurable short-selling enablement.
- Initial and maintenance margin settings, liquidation buffer and leverage.
- Margin-state evaluation and automatic liquidation support.
- Long and short positions, partial covering and realised/unrealised P&L.

The margin model is explicitly educational/simplified. It must not be described as an exact reproduction of NSE/SEBI margin rules.

### 5.4 Portfolio and analytics

The portfolio source represents cash, holdings/positions, average entry price, long/short quantity, realised P&L, unrealised P&L and transaction records in application memory.

`PortfolioIntelligence` provides structures/calculations for portfolio overview, positions, sector allocation, exposure, concentration, risk warnings, drawdown, performance and snapshots. Some analytics are therefore already present and should be extended, not duplicated.

### 5.5 Historical data and backtesting

Present in source:

- `HistoricalBar`, `HistoricalSeries` and `HistoricalDataSet`.
- CSV load/save for historical series.
- Synthetic historical-series generation.
- `MarketReplay`.
- Strategy interface and sample strategies including Buy-and-Hold and Moving-Average-Crossover.
- `BacktestEngine` using market, broker, risk, execution, matching and portfolio components.
- Backtest metrics including equity curve, trades, benchmark return, transaction costs and drawdown-related fields.
- `BacktestConfig` has starting cash, flat `commissionPerOrder`, `slippageBps`, optional benchmark symbol and risk configuration.

The historical dataset currently documents a simplifying equal-step-count alignment rule across symbols. It is not a general exchange-calendar alignment engine.

### 5.6 What-If simulation

The source contains:

- `BullScenario`: uniform percentage increase for all market stocks.
- `BearScenario`: uniform percentage decrease for all market stocks.
- `CustomScenario`: symbol-specific percentage changes.
- `SimulationEngine::run`: read-only use of the real portfolio/market to calculate baseline and hypothetical values for holdings.

The implementation protects the real market and portfolio from mutation by accepting const references. It is a useful starting point, but it is not yet a full cloned-portfolio trade simulator. The inspected calculation does not model a hypothetical cash ledger, full hypothetical order execution, a complete Indian transaction-cost schedule, or a full pre/post portfolio-risk comparison.

### 5.7 Qt GUI

The root `GUI/mainwindow.cpp` constructs these pages:

- Dashboard.
- Market.
- Stock Detail.
- Trading.
- Portfolio.
- Risk.
- Charts.
- Historical Replay.
- Backtesting.

`AppContext` constructs a seeded market, market index, a new portfolio using `AppConfig::startingCash`, execution service, broker and portfolio intelligence. It records an initial snapshot.

`AppContext::advanceTick()` calls the synthetic `market_.tick()`, updates the index, calls `broker_.onMarketUpdate()`, records a snapshot and emits UI state changes. `MainWindow` has an `Advance Market Tick` button. This confirms the current Qt GUI uses manual synthetic progression; live-feed mode must be designed as a separate update path.

## 6. Persistence and external connectivity

| Capability | State in supplied snapshot |
|---|---|
| Historical-series CSV import/export | Present in source |
| User login/authentication | Not found |
| SQLite/PostgreSQL application database | **Present** — SQLite 3.54.1 amalgamation (`sqlite3`) + `marketsim_db` connection/schema manager (Phase 2A) |
| Persistent user account | Not found |
| Persistent cash/positions across restart | Not found |
| Persistent orders/fills/trade history across restart | Not found |
| External market-data API adapter | Not found |
| WebSocket market-data client | Not found |
| C++ HTTP backend/API server | **Present** — `marketsim_backend` (cpp-httplib, Phase 1 PoC) |
| React/web frontend | Not found |
| Manual Qt synthetic tick control | Present in source |

The application currently creates a new `Portfolio` in `AppContext` construction. The source snapshot does not show application account restoration from durable storage.

## 7. Tests and build configuration

Test source files present in the archive:

- `TESTS/Phase3tests.cpp`
- `TESTS/phase3stoptests.cpp`
- `TESTS/phase4tests.cpp`
- `TESTS/phase5portfoliotests.cpp`
- `TESTS/phase3integrationtests.cpp` (empty in the supplied snapshot)

The test sources use check counters and cover execution, order behaviour, historical/replay/backtesting and portfolio-intelligence behaviour.

The root `cmakelists.txt` defines the `marketsim_core` static library, a console `marketsim` target, a conditional Qt 6 `marketsim_gui` target, and includes the `backend/` subdirectory. `backend/CMakeLists.txt` defines `sqlite3` (official SQLite 3.54.1 amalgamation static library), `marketsim_db` (connection management, WAL mode, foreign keys, schema versioning, transaction guards), `marketsim_backend` (HTTP server linking core and db), and `db_smoke_tests`.

The test suites verified on branch `feature/marketsim-upgrade` (12 November 2026):

- `phase3_tests.exe` — 106 checks, 0 failed — PASSED
- `phase3_stop_tests.exe` — 186 checks, 0 failed — PASSED
- `phase4_tests.exe` — 163 checks, 0 failed — PASSED
- `phase5_tests.exe` — 249 checks, 0 failed — PASSED
- `db_smoke_tests.exe` — 34 checks, 0 failed — PASSED
- `phase2b_tests.exe` — 73 checks, 0 failed — PASSED
- `http_api_tests.exe` — 40 checks, 0 failed — PASSED
- `hardening_tests.exe` — 96 checks, 0 failed — PASSED
- **Total: 947 checks, 0 failed across 8 test suites (100% pass rate)**

### 7.4 Phase 2B Persistent Paper Trading System (Complete)

- **Authentication**: Single-user account setup, login, logout, PBKDF2-SHA256 password hashing (100,000 iterations via Windows BCrypt API), 64-character hex cryptographically secure session tokens, session expiry and revocation middleware.
- **Account Management**: Single account per user, virtual capital in INR, immutable initial capital, integer paise precision accounting (zero float drift).
- **Cash Ledger**: Append-only transaction ledger with running balance, tracking INITIAL_DEPOSIT, BUY, SELL, RESERVE, RELEASE.
- **Portfolio Persistence**: Durable positions table (longs and shorts, quantities, average entry prices, realised P&L), seamless state reconstruction on startup via chronological fill replay.
- **Order & Execution Persistence**: Complete lifecycle persistence for Market, Limit, Stop, StopLoss, TakeProfit, StopLimit orders; fill-level audit records; idempotency key enforcement.
- **REST API**:
  - `GET /api/v1/health`
  - `GET /api/v1/auth/setup-status`
  - `POST /api/v1/auth/setup`
  - `POST /api/v1/auth/login`
  - `POST /api/v1/auth/logout`
  - `GET /api/v1/auth/me`
  - `GET /api/v1/account`
  - `GET /api/v1/portfolio/summary`
  - `GET /api/v1/portfolio/holdings`
  - `GET /api/v1/portfolio/ledger`
  - `GET /api/v1/orders`
  - `POST /api/v1/orders`
  - `DELETE /api/v1/orders/{id}`
  - `GET /api/v1/trades`
- **Restart Restoration**: Verified offline restart cycle (both in core engine and live over HTTP) preserving exact capital, cash balances, positions, open orders, and audit trail.

### 7.5 Stage 1 React Web Frontend (Added — Standalone Client)

- **Location**: `frontend/` (completely decoupled from CMake build).
- **Stack**: React 18, TypeScript 5.5, Vite 5.4, Tailwind CSS 3.4, Radix UI primitives, Lucide icons, Apache ECharts (`echarts-for-react`), TradingView Lightweight Charts (`lightweight-charts`).
- **Design System**: Premium light-theme terminal inspired by modern NSE interfaces (background `#F7F8FC`, primary surface `#FFFFFF`, accents `#373080` / `#6257A6` / `#F2B632`).
- **Implemented Screens & Widgets**:
  - `LoginPage`: Single-user authentication interface (currently uses mock auth with `demo` / `demo1234`).
  - `AppShell`: Responsive navigation shell with collapsible `Sidebar` and `Topbar` (displays "Simulated Data" quote mode badge).
  - `DashboardPage`:
    - `IndicesStrip`: Real-time index tracker for NIFTY 50, SENSEX, BANK NIFTY, INDIA VIX.
    - `MetricCard`: Four primary portfolio KPI cards (Portfolio Value, Day's P&L, Total Unrealised P&L, Available Margin).
    - `PortfolioChart`: Interactive ECharts equity curve.
    - `SectorPerformance`: ECharts doughnut allocation breakdown.
    - `MarketBreadth`: Advances vs Declines ratio visualization.
    - `GainersLosers`: Top market movers widget.
    - `WatchlistWidget`: Compact watchlist with instant quotes.
    - `RecentTransactions`: Audit log of latest paper executions.
  - `PlaceholderPage`: Placeholder screens for subsequent stages: Markets, Trading, Portfolio, Analytics, Scenario Lab, Backtesting, Settings.
- **Service & Domain Layer**:
  - Typed TypeScript definitions in `src/types/index.ts` (`Quote`, `Holding`, `OrderRecord`, `PortfolioSummary`, `Transaction`, `MarketIndex`).
  - Mock service layer in `src/services/api.ts` (`AuthApi`, `MarketApi`, `PortfolioApi`, `WatchlistApi`, `OrdersApi`).
- **Build Status**:
  - `npm run build` (`tsc -b && vite build`): **Succeeded** (dist output verified).
  - `npm run lint` (`eslint .`): 1 type error in `SectorPerformance.tsx` (explicit `any`) and 4 component export warnings.
- **Integration Status**:
  - Standalone mock mode: **Not yet connected** to the `marketsim_backend` C++ HTTP server.
  - Dependencies (`frontend/node_modules/`), dist build output (`frontend/dist/`), and build cache (`*.tsbuildinfo`) are excluded from Git via `.gitignore`.
  - Existing C++ trading engine, broker, and matching engine remain intact and unmodified.

### 7.6 Backend Hardening Milestone (Complete)

- **Persistent Unique Order & Fill IDs**:
  - Root-cause fix for restart collision defect (e.g. order ID 461 reused across restarts).
  - SQLite-backed sequence table `id_sequences` (`order_id`, `fill_id`) tracks monotonic counters.
  - `MatchingEngine` initialized on startup with sequence offset from database (`startOrderId`, `startFillId`).
  - Perfect alignment: internal engine ID == persistent DB `order_id` == API-visible ID.
  - Strict `INSERT` statements with database `UNIQUE` constraints prevent silent data loss or duplicates.
- **Open Order Restoration**:
  - Restores active `ACCEPTED` and `PARTIAL` limit orders into the live execution engine and order books upon startup.
  - Reconstructs remaining quantities without duplicating cash reservations or database records.
- **Atomic Financial Persistence**:
  - Unified single-transaction execution (`OrderService::persistExecution`): order record, fill records, cash ledger entries, and position mutations commit or rollback atomically.
- **Password Hashing Upgrade**:
  - Upgraded work factor from 100,000 to **600,000 iterations** PBKDF2-HMAC-SHA256 via Windows BCrypt.
  - Self-describing, extensible format: `pbkdf2-sha256$600000$<salt>$<hash>`.
  - Unique 16-byte random salt per hash.
  - Automatic migration of legacy 100,000-iteration hashes upon successful user login.
  - Benchmark: ~110 ms for 600,000 iterations (responsive yet resilient against brute-force).
- **Hashed Session Tokens**:
  - Raw 64-char hex tokens returned to client only once upon login and never stored in persistent storage.
  - Database stores cryptographic `SHA-256(raw_token)` as `sessions.token_hash PRIMARY KEY`.
  - Schema migration v2 -> v3 safely revokes previous sessions and enforces token hashing.
- **SQLite synchronous=FULL Durability**:
  - `PRAGMA synchronous = FULL` in WAL mode for crash-proof financial durability.
  - Latency benchmark (100 commits): NORMAL avg 0.0106 ms/commit vs FULL avg 0.3218 ms/commit.

### 7.7 Backend Verification & Frontend Integration Milestone (Complete)

- **Backend Acceptance Gaps Resolved & Verified**:
  - Restores every supported persistent order type, including `PENDING` stop-type orders (`STOP`, `STOP_LOSS`, `TAKE_PROFIT`, `STOP_LIMIT`) via `ExecutionService::restoreStopOrder`.
  - Restores `ACCEPTED` and `PARTIAL` limit orders via `ExecutionService::restoreLimitOrder` preserving exact database `order_id` in the matching engine.
  - Verified restored orders can be executed or cancelled with exact engine/database ID mapping and instant cash/quantity reservation releases.
  - Implemented `AppState::reloadPortfolio()` to guarantee in-memory portfolio reconciliation with durable database state in case of persistence failure.
  - New dedicated verification suite `TESTS/acceptance_gap_tests.cpp` (32/32 checks passing).
- **REST API Endpoints Audited & Expanded**:
  - Created `backend/api/v1/market_handler.h` implementing:
    - `GET /api/v1/market/stocks`: Live quotes for all seeded instruments.
    - `GET /api/v1/market/stocks/:symbol`: Instrument details, quotes, and price history.
    - `GET /api/v1/market/index`: MarketSim 50 benchmark index calculation.
    - `POST /api/v1/market/tick`: Simulated clock advance, price discovery, stop trigger evaluation, and margin enforcement.
  - Full API specification published in root `REST_API.md`.
- **React Frontend Integration (Stages 1–3)**:
  - `frontend/src/lib/apiClient.ts`: Lightweight client with Bearer token authentication.
  - `frontend/src/pages/SetupPage.tsx`: First-launch administrator creation & virtual capital setup.
  - `frontend/src/services/api.ts`: Real API wiring for `AuthApi`, `MarketApi`, `PortfolioApi`, `OrdersApi`.
  - Frontend production build (`npm run build`) and linting (`npm run lint`): 100% passing.
- **Verification Results**:
  - `db_smoke_tests.exe`: 34 checks passing
  - `phase2b_tests.exe`: 73 checks passing
  - `hardening_tests.exe`: 96 checks passing
  - `acceptance_gap_tests.exe`: 32 checks passing
  - `phase3_tests.exe`: 106 checks passing
  - `phase3_stop_tests.exe`: 186 checks passing
  - `phase4_tests.exe`: 163 checks passing
  - `phase5_tests.exe`: 249 checks passing
  - Total: 939 sandboxed checks + 40 HTTP tests = 979 checks (100% passing).

### 7.8 Real-Time NSE Market Data & Angel One SmartAPI Infrastructure (Complete — 15 November 2026)

- **Audit of Synthetic Market & MSEX Dependencies**:
  - Eliminated hardcoded placeholder exchange `"MSEX"` in `backend/api/v1/market_handler.h`, migrating exchange identity to `"NSE"`.
  - Added non-mutating `Market::applyLiveQuote(...)` to `Market/Market.h` and `.cpp` allowing external live quotes to update prices, spreads, volume, and OHLC bars directly without calling `PriceEngine`.
- **Provider-Independent Market Data Architecture**:
  - Implemented `MarketDataProvider` abstract interface (`backend/market_data/market_data_provider.h`) defining lifecycle hooks (`connect`, `disconnect`, `getStatus`, `subscribe`, `unsubscribe`), `NormalizedQuote` schema, and subscription management.
  - Implemented `AngelOneSmartAPIProvider` (`backend/market_data/angel_one_provider.h` & `.cpp`) supporting credentials injection, tick parsing, token-to-symbol resolution, and simulated reconnection loops.
- **NSE Instrument Master & Angel One Token Mapping**:
  - Added `nse_instruments` table in SQLite (`backend/db/schema.cpp`) with composite indices `(exchange, exchange_token)` and `symbol`.
  - Seeded top NSE Nifty 50 instruments (`RELIANCE: 2885`, `TCS: 11536`, `INFY: 1594`, etc.) and backward-compatible simulation tokens (`NOVA: 90001`, `QBIT: 90002`).
  - Implemented `NseInstrumentService` (`backend/market_data/nse_instrument_service.h` & `.cpp`) for durable token lookups.
- **Normalized Quote Update Pipeline**:
  - Implemented `QuotePipeline` (`backend/market_data/quote_pipeline.h` & `.cpp`) with quote validation, time drift checks, staleness detection, and dispatch to `Market`, `MarketIndex`, `ExecutionService` (stop triggers & margin checks), and `WebSocketBroadcaster`.
- **WebSocket Streaming from C++ Backend to React**:
  - Implemented `WebSocketBroadcaster` (`backend/market_data/websocket_broadcaster.h` & `.cpp`) with RFC 6455 support via `cpp-httplib`.
  - Serves live quote streaming on `ws://localhost:8080/ws/quotes` and `/api/v1/ws/quotes` with per-symbol client subscription filtering and keep-alive ping/pong frames.
- **NSE Market Session State Machine**:
  - Implemented `MarketSessionManager` (`backend/market_data/market_session.h` & `.cpp`) evaluating Indian Standard Time (UTC+05:30) for states: `PRE_OPEN` (09:00–09:15), `OPEN` (09:15–15:30), `CLOSED` (15:30–09:00), and `HOLIDAY` (weekends and declared NSE holidays).
  - Exposed via `GET /api/v1/market/session`.
- **LIVE Mode Enforcement**:
  - Enforced `MarketDataMode::LIVE` in `AppState` and `market_handler.h`. In `LIVE` mode, synthetic tick generation via `POST /api/v1/market/tick` is strictly rejected with HTTP 400.
  - Exposed mode inspection and switching via `GET /api/v1/market/mode` and `POST /api/v1/market/mode`.
- **Deterministic Test Suite**:
  - Created `TESTS/market_data_tests.cpp` covering 9 comprehensive test suites (82 checks, 0 failed — 100% PASS).
  - Linked `ws2_32` and `bcrypt` into `marketsim_services` for consistent Windows MinGW networking.
- **Verification Results**:
  - `market_data_tests.exe`: 82 checks passing (100%)
  - `acceptance_gap_tests.exe`: 32 checks passing (100%)
  - `hardening_tests.exe`: 96 checks passing (100%)
  - `phase2b_tests.exe`: 73 checks passing (100%)
  - `db_smoke_tests.exe`: 34 checks passing (100%)
  - `http_api_tests.exe`: 40 checks passing (100%)
  - `frontend build & lint`: 100% passing (0 errors)

### 7.9 Advanced Quantitative Analytics & What-If Simulation (Complete — 15 November 2026)

- **Backend Architecture & REST Endpoints**:
  - Implemented `backend/api/v1/analytics_handler.h` registered in `server_main.cpp` with Bearer auth:
    - `GET  /api/v1/analytics/overview`: Portfolio overview with cash, equity, invested amount, and returns.
    - `GET  /api/v1/analytics/risk-metrics`: Statistical VaR (95%/99%), CVaR (95%/99%), annualized Sharpe ratio, Sortino downside ratio, annualized volatility, and drawdown analytics from snapshot history. Returns graceful explicit unavailable state when history < 10 snapshots.
    - `GET  /api/v1/analytics/allocation`: Sector allocation percentages, Herfindahl concentration index, effective position count, and position exposures.
    - `GET  /api/v1/analytics/performance`: Realized and unrealized P&L audit breakdown.
    - `POST /api/v1/analytics/whatif`: Isolated hypothetical trade evaluation (supports single and multi-trade sequences with feasibility gates on cash and position availability).
    - `POST /api/v1/analytics/stress-test`: Shock testing across individual symbols, sectors, or market-wide price percentage shifts.
    - `POST /api/v1/analytics/rebalance`: Target-weight portfolio rebalancing simulation calculating required BUY/SELL trade orders and estimated transaction costs/taxes.
    - `POST /api/v1/analytics/montecarlo`: Geometric Brownian Motion (GBM) simulation generating percentile paths (p5, p25, p50, p75, p95), horizon VaR (95%/99%), and terminal distributions.
    - `GET  /api/v1/analytics/efficient-frontier` & `POST /api/v1/analytics/efficient-frontier`: Markowitz mean-variance optimization generating the efficient frontier curve, Minimum Variance Portfolio, and Maximum Sharpe Tangency Portfolio.
    - `GET  /api/v1/analytics/correlation`: Historical return correlation matrix endpoint with explicit unavailable reason when tick series is not yet stored.
- **Strict Isolation Guarantee**:
  - Every What-If, stress test, rebalancing, and Monte Carlo computation operates strictly on cloned hypothetical state. Real `Portfolio` cash, holdings, `Market` quotes, and persistent transaction ledgers are 100% unmutated.
- **Frontend Upgrades**:
  - Upgraded `AnalyticsPage`:
    - Added `RiskMetricsCards` displaying live backend VaR 95/99%, CVaR 95/99%, Sharpe, Sortino, volatility, and peak equity with explicit awaiting-snapshots state.
    - Added `EfficientFrontierChart` rendering the ECharts Markowitz efficient frontier curve with interactive hover tooltips and tangency portfolio weights.
    - Added `CorrelationHeatmap` displaying correlation state and tracked portfolio instruments.
  - Upgraded `ScenarioLabPage`:
    - Upgraded `ScenarioForm` to support 4 simulation modes: Multi-Trade What-If, Price Shock Stress Testing (symbol/sector/market-wide), Portfolio Rebalancing (target weights), and Monte Carlo (GBM paths).
    - Upgraded `ScenarioComparison` displaying before vs. after cards, affected position tables, rebalancing trade tickets, and ECharts GBM trajectory percentile fan charts.
  - Added full `AnalyticsApi` client service in `frontend/src/services/api.ts` connecting all calculations to C++ HTTP endpoints.
- **Verification Results**:
  - `analytics_tests.exe`: 69 checks passing (100%)
  - `market_data_tests.exe`: 109 checks passing (100%)
  - `acceptance_gap_tests.exe`: 32 checks passing (100%)
  - `hardening_tests.exe`: 96 checks passing (100%)
  - `phase2b_tests.exe`: 73 checks passing (100%)
  - `db_smoke_tests.exe`: 34 checks passing (100%)
  - Total Sandboxed Backend Checks: 413 checks, 0 failed across all active suites (100% PASS).
  - Frontend production build (`npm run build`): 100% passing (2,607 modules transformed, 0 errors).
  - Frontend linting (`npm run lint`): 100% passing (0 errors, 0 warnings).

## 8. Live Angel One SmartAPI Connection (Milestone 17)
- **Live Provider Implementation**:
  - `AngelOneLiveConnection`: Background worker thread managing REST auth, token acquisition, WSS feed, binary packet decoding, 30s heartbeat, and exponential backoff reconnection.
  - Native Windows WinHTTP stack for TLS 1.2/1.3 without external OpenSSL dependency conflicts.
  - Native Windows BCrypt implementation of RFC 6238 TOTP generator.
  - SmartAPI endpoints:
    - Auth: `POST https://apiconnect.angelone.in/rest/auth/angelbroking/user/v1/loginByPassword`
    - WebSocket: `wss://smartapisocket.angelone.in/smart-stream`
  - Binary parsing: Little-endian LTP (Mode 1, 43 bytes) and Quote (Mode 2, 91 bytes) with paise-to-INR conversion and exchange timestamps.
  - Integration: Quotes flow through `QuotePipeline` -> `Market::applyLiveQuote()` -> `WebSocketBroadcaster` -> frontend `/ws/quotes`.
  - Credentials: Read from environment variables `ANGELONE_API_KEY`, `ANGELONE_CLIENT_CODE`, `ANGELONE_PIN`, `ANGELONE_TOTP_SECRET`.
  - Safety: `.env` and `.env.local` excluded in `.gitignore`. Safe `.env.example` template provided. No credentials logged, displayed, or routed to clients. Synthetic prices strictly disabled in LIVE mode. All trades execute in local matching engine (zero real broker orders).

## 8. Documentation conflicts

The supplied docs are inconsistent with the source tree:

- `README.md` describes an older console-only project with a small fictional-stock MVP.
- `PROJECT_CONTEXT.md` says Phase 3 is current and instructs Claude to build complete files, but the source tree includes more advanced historical, backtest, analytics and Qt GUI modules.
- `PHASE_HISTORY.md` describes an earlier phase progression and is not a complete description of the current source tree.
- `CURRENT_STATE.md` describes Phase 4/5 as future even though the archive contains historical replay, backtesting, portfolio intelligence and a Qt GUI.

This newly prepared file should replace the stale root `CURRENT_STATE.md` only after it is copied into the actual local project and checked against that working tree.

## 9. Capabilities status and remaining work for the agreed direction

1. **Single-user login and secure local session**: ✅ Completed (Windows BCrypt PBKDF2-SHA256, session tokens, `/api/v1/auth/*`).
2. **SQLite repositories and durable account/portfolio/trade state**: ✅ Completed (SQLite 3.54.1, integer paise ledger, positions, orders, fills).
3. **C++ HTTP backend layer**: ✅ Completed (`marketsim_backend` using cpp-httplib, 14 REST endpoints).
4. **React + TypeScript web frontend**: 🟡 Stage 1 UI implemented under `frontend/` (Vite + React + Tailwind shell, login, and dashboard with mock data; connection to C++ backend pending in Stage 2).
5. **Persistent transaction ledger and restart recovery**: ✅ Completed (verified in `phase2b_tests` and `http_api_tests`).
6. **Provider adapter for authorised market data**: ✅ Completed (Provider-independent `MarketDataProvider` interface + `AngelOneSmartAPIProvider` with NSE instrument master token mapping & credential readiness for Angel One SmartAPI).
7. **WebSocket real-time quote streaming**: ✅ Completed (`ws://localhost:8080/ws/quotes` streaming `NormalizedQuote` frames to React with subscription filtering and session events).
8. **Indian transaction-cost breakdown for simulated trades**: Pending.
9. **What-If scenario UI and more complete hypothetical trade/cash/risk impact calculations**: Pending.
10. **Full Web Trading, Markets, Portfolio, and Analytics pages**: Pending (Stage 2+ frontend slices).

## 10. Rules for updating this document

- Record only code that exists and has been tested or clearly label it as unverified.
- Update the test section with exact commands, counts and outcomes.
- Record the date and branch/commit used for each state update.
- Do not copy historical test counts forward as if they were rerun.
- Keep planned items in `ROADMAP.md`, not in the implemented-feature list.
