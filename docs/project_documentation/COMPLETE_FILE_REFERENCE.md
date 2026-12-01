# MarketSim — Complete File-by-File Reference

> **Exclusions Note**: Third-party/generated directories and files are excluded from per-file documentation: `frontend/node_modules/`, `.git/`, `build/`, `frontend/dist/`, `.stage5-backup-20261115-124327/`, `data/`, compiled binaries (`*.exe`, `*.o`, `*.obj`, `*.a`), SQLite runtime DBs (`*.db*`), `.tsbuildinfo`, `.env` / `frontend/.env.local` (never inspected to protect secrets), and ZIP archives (`*.zip`). Vendored third-party libraries (`backend/vendor/httplib/httplib.h`, `backend/vendor/sqlite/*`) are documented by their architectural role.

---

## 1. Root Configuration, Build & Scripts

| Exact Relative Path | Responsibility | Key Symbols / Contents | Dependents | Architecture Role |
|---|---|---|---|---|
| `cmakelists.txt` | Top-level CMake build definition (`C++17`). | Targets: `marketsim_core`, `marketsim`, `marketsim_gui` (optional Qt6), `add_subdirectory(backend)`. | All C++ builds | Root build orchestrator |
| `.gitignore` | Excludes build outputs, binaries, DBs, `.env*`, `node_modules/`, `dist/`. | Secret & artifact exclusion rules | Git | Repository hygiene & security |
| `.env.example` | Placeholder-only Angel One & server env template. | `ANGELONE_API_KEY`, `ANGELONE_CLIENT_CODE`, `ANGELONE_PIN`, `ANGELONE_TOTP_SECRET`, `MARKETSIM_HOST`, `MARKETSIM_PORT` | `start-marketsim.ps1` | Configuration template |
| `start-marketsim.ps1` | Loads `.env` into process env silently and launches `marketsim_backend.exe`. | Env parser loop | Developers/Users | Safe backend launcher |
| `APPLY_STAGE5_INTEGRATION.ps1` | Historical Stage 5 integration patch script. | PowerShell archive/patch logic | — | Legacy setup script |
| `main.cpp` | Entry point for legacy console application (`marketsim`). | `main()`, `createSeededMarket()`, `Menu` | `UI/menu.*` | Console executable entry |
| `.vscode/settings.json` | Editor workspace settings. | IDE config | VS Code | Developer tooling |

---

## 2. Core C++ Domain Engine (`marketsim_core`)

### 2.1 Market & Seed (`market/`, `app/`)
| Exact Relative Path | Responsibility | Key Classes / Functions | Dependents | Architecture Role |
|---|---|---|---|---|
| `market/market.h`, `market/market.cpp` | In-memory equity universe, quotes, and price history. | `Stock`, `Instrument`, `Quote`, `Market` (`applyLiveQuote`, `setPrice`, `tick`, `highestPrice`, `lowestPrice`), `sectorToString` | `ExecutionService`, `PortfolioAnalyzer`, `BacktestEngine`, `AppState`, `market_handler.h` | Core market state |
| `market/Marketindex.h`, `market/Marketindex.cpp` | Simulated `MarketSim 50` basket index calculation. | `MarketIndex` (`update`, `value`, `change`, `percentChange`, `basket`) | `AppState`, `market_handler.h`, `QuotePipeline` | Internal benchmark index |
| `market/Marketstatistics.h`, `market/marketstatistics.cpp` | Market breadth and summary statistics over `Market`. | `MarketStatistics` | `UI/menu.*`, `GUI/*` | Core market stats |
| `market/priceengine.h`, `market/priceengine.cpp` | Deterministic/synthetic price tick generator. | `PriceEngine` | `Market::tick()` | Synthetic price driver |
| `app/marketseed.h`, `app/marketseed.cpp` | Seeds initial equity universe & `MarketSim 50` basket. | `createSeededMarket()`, `createMarketIndex()` | `AppState::initialize()`, `main.cpp`, `GUI/appcontext.cpp` | Market bootstrapper |

### 2.2 Trading, Execution & Broker (`execution/`, `trading/`, `broker/`)
| Exact Relative Path | Responsibility | Key Classes / Functions | Dependents | Architecture Role |
|---|---|---|---|---|
| `execution/order.h`, `execution/order.cpp` | Order, Fill, and execution error types. | `Order`, `Fill`, `OrderSide`, `OrderType`, `OrderStatus`, `ExecutionError`, `OrderRejectedError` | `OrderBook`, `MatchingEngine`, `ExecutionService`, `OrderService` | Execution primitives |
| `execution/orderbook.h`, `execution/orderbook.cpp` | Per-symbol bid/ask price-time priority book. | `OrderBook` (`add`, `cancel`, `bestBid`, `bestAsk`) | `MatchingEngine` | Limit order book |
| `execution/matchingengine.h`, `execution/matchingengine.cpp` | Matches executable orders, emits fills, refreshes liquidity ladder. | `MatchingEngine` (`submit`, `submitOrder`, `cancel`, `refreshLiquidity`, `allocateOrderId`) | `ExecutionService` | Core matching engine |
| `execution/executionservice.h`, `execution/executionservice.cpp` | Orchestrates order validation, stop-order triggers, matching, cash/share reservation, and settlement. | `ExecutionService` (`placeOrder`, `cancelOrder`, `onMarketPriceUpdate`, `reservedCash`, `openUserOrders`), `OrderReceipt` | `Broker`, `AppState`, `QuotePipeline`, `EngineRestoration`, `OrderService` | Execution coordinator |
| `broker/broker.h`, `broker/broker.cpp` | Facade wrapping `ExecutionService` for order submission and cancellation. | `Broker` (`submitOrder`, `cancelOrder`) | `orders_handler.h`, `BacktestEngine`, `GUI/*` | Broker abstraction |
| `trading/trading.h`, `trading/trading.cpp` | Legacy/console trading helper types. | `TradeRequest`, `TradingService` | `UI/menu.*` | Core trading helpers |

### 2.3 Portfolio, Risk, Analytics, Simulation, Historical & Backtest
| Exact Relative Path | Responsibility | Key Classes / Functions | Dependents | Architecture Role |
|---|---|---|---|---|
| `portfolio/portfolio.h`, `portfolio/portfolio.cpp` | Cash, long holdings, short positions, transaction audit trail, and stateless analyzer. | `Portfolio` (`applyBuy`, `applySell`, `applyBuyFill`, `applySellFill`), `Holding`, `Transaction`, `PortfolioAnalyzer` | `ExecutionService`, `PortfolioService`, `PortfolioIntelligence`, `portfolio_handler.h` | Core accounting state |
| `risk/riskmanager.h`, `risk/riskmanager.cpp` | Pre-trade validation, margin assessment, buying power, liquidation sizing. | `RiskManager` (`validate`, `assess`, `buyingPower`, `liquidationQuantity`), `RiskConfig`, `AccountRisk` | `ExecutionService`, `PortfolioIntelligence` | Pre-trade risk gate |
| `analytics/PortfolioIntelligence.h`, `analytics/PortfolioIntelligence.cpp` | Read-only portfolio metrics, sector allocation, concentration (HHI), drawdown, and bounded snapshot history. | `PortfolioIntelligence` (`overview`, `allocation`, `risk`, `performance`, `recordSnapshot`, `history`) | `AppState`, `analytics_handler.h`, `portfolio_handler.h`, `GUI/*` | Quantitative analytics core |
| `simulation/simulation.h`, `simulation/simulation.cpp` | Polymorphic read-only price-shift scenario engine. | `Scenario`, `BullScenario`, `BearScenario`, `CustomScenario`, `SimulationEngine` | `analytics_tests`, `GUI/*` | Isolated what-if core |
| `historical/historicaldata.h`, `historical/historicaldata.cpp` | Historical OHLCV bar datasets and loaders. | `HistoricalBar`, `HistoricalDataSet` | `MarketReplay`, `BacktestEngine` | Historical data model |
| `historical/marketreplay.h`, `historical/marketreplay.cpp` | Step-by-step historical bar replay driver. | `MarketReplay` | `BacktestEngine`, `GUI/replaypage.*` | Replay clock |
| `backtest/strategy.h`, `backtest/strategy.cpp` | Trading strategy interface & built-in strategies (`SMA Crossover`, `RSI Mean Reversion`, `Buy & Hold`). | `Strategy`, `OrderIntent`, `SmaCrossoverStrategy`, `RsiMeanReversionStrategy`, `BuyAndHoldStrategy` | `BacktestEngine`, `GUI/backtestpage.*` | Strategy definitions |
| `backtest/backtestengine.h`, `backtest/backtestengine.cpp` | Isolated historical backtest runner reusing `Broker` & `MatchingEngine`. | `BacktestEngine`, `BacktestConfig`, `BacktestResult` | `GUI/backtestpage.*`, `TESTS/phase4tests.cpp` | Backtesting engine |

---

## 3. Backend Server, Persistence & Live Market Data (`backend/`)

### 3.1 Entry Point, Build & Vendors
| Exact Relative Path | Responsibility | Key Symbols | Dependents | Architecture Role |
|---|---|---|---|---|
| `backend/CMakeLists.txt` | Builds `sqlite3`, `marketsim_db`, `marketsim_services`, `marketsim_backend`, and 9 test executables. | CMake targets | CMake | Backend build config |
| `backend/server_main.cpp` | HTTP/WebSocket server entry point, CORS, route registration, `/ws/quotes` handler. | `main()`, `wsHandler` | Runtime executable | Backend entry point |
| `backend/vendor/httplib/httplib.h` | Vendored third-party single-header HTTP/HTTPS/WebSocket server & client library. | `httplib::Server`, `httplib::SSLClient`, `httplib::ws::WebSocket` | `server_main.cpp`, `angelone_live_connection.cpp` | HTTP/WS transport (3rd-party) |
| `backend/vendor/sqlite/*` | Vendored SQLite `3.54.1` C amalgamation (`sqlite3.c`, `sqlite3.h`, `sqlite3ext.h`, `README.md`). | `sqlite3_*` C API | `marketsim_db` | Embedded DB engine (3rd-party) |

### 3.2 Database Layer (`backend/db/`)
| Exact Relative Path | Responsibility | Key Classes / Functions | Dependents | Architecture Role |
|---|---|---|---|---|
| `backend/db/db_config.h`, `db_config.cpp` | Resolves DB path relative to project root or `MARKETSIM_DB_PATH` / `MARKETSIM_DATA_DIR`. | `resolveDatabasePath()` | `Database::open()` | Path configuration |
| `backend/db/database.h`, `database.cpp` | SQLite connection lifecycle, `WAL` + `synchronous=FULL` + `foreign_keys=ON` PRAGMAs. | `Database` (`open`, `close`, `execute`, `getUserVersion`, `setUserVersion`) | All DB services & tests | DB connection wrapper |
| `backend/db/transaction.h`, `transaction.cpp` | RAII `BEGIN IMMEDIATE` / `COMMIT` / auto-`ROLLBACK` guard. | `Transaction` | `Schema`, `OrderService`, `AccountService` | ACID transaction guard |
| `backend/db/schema.h`, `schema.cpp` | DDL migrations `v1->v2->v3` and `nse_instruments` seeding. | `Schema` (`applyMigrations`, `ensureNseInstrumentsTable`, `migrate_v1_to_v2`, `migrate_v2_to_v3`) | `AppState::initialize()`, tests | Schema & seed manager |
| `backend/db/id_generator.h`, `id_generator.cpp` | Persistent monotonic ID sequences (`order_id`, `fill_id`). | `IdGenerator` (`nextOrderId`, `nextFillId`, `syncFromExisting`) | `OrderService`, `AppState` | Durable ID allocator |

### 3.3 Authentication & Cryptography (`backend/auth/`)
| Exact Relative Path | Responsibility | Key Classes / Functions | Dependents | Architecture Role |
|---|---|---|---|---|
| `backend/auth/crypto.h`, `crypto.cpp` | Windows BCrypt PBKDF2-SHA256 (`600k` iterations), constant-time verify, SHA-256 token hashing, CSPRNG tokens. | `hashPassword`, `verifyPassword`, `needsRehash`, `sha256Hex`, `generateSessionToken` | `AuthService`, `hardening_tests` | Security & crypto |
| `backend/auth/auth_service.h`, `auth_service.cpp` | Single-user creation, login, legacy rehash migration, session issuance/validation/logout. | `AuthService`, `UserRecord`, `SessionRecord` | `AppState`, `auth_handler.h`, `session_middleware.h` | Auth domain service |
| `backend/auth/session_middleware.h` | Extracts Bearer token, validates session, returns `401` on failure. | `requireAuth()` | Protected API handlers | Auth middleware |

### 3.4 Backend Services (`backend/services/`)
| Exact Relative Path | Responsibility | Key Classes / Functions | Dependents | Architecture Role |
|---|---|---|---|---|
| `backend/services/app_state.h`, `app_state.cpp` | Owns runtime mutex, DB, services, core engines, live market data pipeline, and startup restoration. | `AppState` (`initialize`, `setupAccount`, `reloadPortfolio`), `MarketDataMode` | `server_main.cpp`, all `api/v1/*` handlers | Backend state container |
| `backend/services/account_service.h`, `account_service.cpp` | Account creation (`INITIAL_DEPOSIT`) and retrieval. | `AccountService`, `AccountRecord` | `AppState`, `account_handler.h` | Account service |
| `backend/services/ledger_service.h`, `ledger_service.cpp` | Append-only `cash_ledger` credits/debits and balance queries. | `LedgerService`, `LedgerEntry` | `OrderService`, `AccountService`, `portfolio_handler.h` | Cash ledger service |
| `backend/services/instrument_service.h`, `instrument_service.cpp` | Upserts traded symbols into `instruments` table. | `InstrumentService` | `AppState`, `OrderService` | Instrument DB sync |
| `backend/services/order_service.h`, `order_service.cpp` | Single-transaction `persistExecution()`, order status updates, and queries. | `OrderService`, `OrderRecord`, `FillRecord` | `orders_handler.h`, `trades_handler.h`, `EngineRestoration` | Order persistence |
| `backend/services/portfolio_service.h`, `portfolio_service.cpp` | Updates `positions` table per fill and replays `fills` on restart to reconstruct `Portfolio`. | `PortfolioService`, `PositionRecord` | `AppState`, `OrderService` | Position persistence & recovery |
| `backend/services/engine_restoration.h`, `engine_restoration.cpp` | Restores open `LIMIT` / `STOP` orders from DB into `ExecutionService` on restart. | `EngineRestoration` (`restoreOrders`) | `AppState` | Open order recovery |

### 3.5 Live Market Data & WebSocket (`backend/market_data/`)
| Exact Relative Path | Responsibility | Key Classes / Functions | Dependents | Architecture Role |
|---|---|---|---|---|
| `backend/market_data/market_data_provider.h` | Provider abstraction (`IMarketDataProvider`), `NormalizedQuote`, `ProviderStatus`. | `IMarketDataProvider`, `NormalizedQuote`, `ProviderStatus` | `AngelOneSmartAPIProvider`, `QuotePipeline`, `WebSocketBroadcaster` | Market-data interface |
| `backend/market_data/angelone_live_connection.h`, `.cpp` | Env loader, RFC-6238 TOTP, runtime IP/MAC lookup, SmartAPI REST login, WinHTTP `wss://` client, 51B/123B binary packet parser, reconnect loop. | `AngelOneLiveConnection`, `totp::generateTotp`, `env::loadCredentials`, `AngelOneSubscriptionEntry` | `AngelOneSmartAPIProvider`, `market_data_tests` | Broker feed adapter |
| `backend/market_data/angel_one_provider.h`, `.cpp` | Wraps `AngelOneLiveConnection`, resolves DB tokens (`nse_instruments`) to symbols, tracks subscription stats. | `AngelOneSmartAPIProvider` | `AppState`, `market_handler.h` | Live provider service |
| `backend/market_data/nse_instrument_service.h`, `.cpp` | SQLite queries for `nse_instruments` (`getBySymbol`, `getByExchangeToken`, `getAllActive`, `upsert`). | `NseInstrumentService`, `NseInstrumentRecord` | `AppState`, `AngelOneSmartAPIProvider` | Token-to-symbol master |
| `backend/market_data/quote_pipeline.h`, `.cpp` | Validates quotes, rejects time drift, flags staleness, routes index vs stock quotes, notifies listeners. | `QuotePipeline`, `PipelineStats` | `AppState`, `market_handler.h` | Quote ingestion pipeline |
| `backend/market_data/market_session.h`, `.cpp` | IST (`UTC+05:30`) session state machine (`PRE_OPEN`, `OPEN`, `CLOSED`, `HOLIDAY`), explicit 2026 NSE 16-holiday calendar. | `MarketSessionManager` (`getSessionState`, `isHolidayCalendarConfigured`, `isNseHoliday`) | `AppState`, `market_handler.h` | Exchange calendar & session |
| `backend/market_data/websocket_broadcaster.h`, `.cpp` | Thread-safe `/ws/quotes` client registry and JSON tick/session broadcaster. | `WebSocketBroadcaster` | `server_main.cpp`, `AppState` | Real-time frontend push |

### 3.6 REST API Handlers (`backend/api/`)
| Exact Relative Path | Responsibility | Endpoints | Architecture Role |
|---|---|---|---|
| `backend/api/health_handler.h` | Health check JSON response. | `GET /api/health`, `GET /api/v1/health` | Health probe |
| `backend/api/json_utils.h` | Lightweight JSON string parser/escaper & INR paise formatting helpers. | `SimpleJsonParser`, `escapeJsonString`, `formatInrDouble`, `formatInrPaise` | Shared API utilities |
| `backend/api/v1/auth_handler.h` | Setup status, first-time setup, login, logout, current user. | `/api/v1/auth/{setup-status,setup,login,logout,me}` | Auth REST API |
| `backend/api/v1/account_handler.h` | Account balances and reset/info. | `GET /api/v1/account` | Account REST API |
| `backend/api/v1/portfolio_handler.h` | Portfolio summary (invested cost, MV, equity, P&L), history, holdings, cash ledger. | `/api/v1/portfolio/{summary,history,holdings,ledger}` | Portfolio REST API |
| `backend/api/v1/orders_handler.h` | Order placement, open/all orders query, order cancellation. | `/api/v1/orders`, `/api/v1/orders/:id` | Trading REST API |
| `backend/api/v1/trades_handler.h` | Executed fills history. | `GET /api/v1/trades` | Trades REST API |
| `backend/api/v1/market_handler.h` | Stocks, single stock, `MarketSim 50` index, 5 live indices + benchmark, synthetic tick, session, mode, `live-status`. | `/api/v1/market/{stocks,index,indices,tick,session,mode,live-status}` | Market Data REST API |
| `backend/api/v1/analytics_handler.h` | Overview, risk metrics (VaR/CVaR/Sharpe/Sortino/drawdown), allocation/HHI, performance, What-If, stress test, rebalance, Monte Carlo, correlation, Efficient Frontier. | `/api/v1/analytics/*` | Quantitative Analytics REST API |

---

## 4. React + TypeScript Frontend (`frontend/`)

### 4.1 Configuration & Bootstrap
| Exact Relative Path | Responsibility | Key Contents |
|---|---|---|
| `frontend/package.json`, `package-lock.json` | NPM dependencies and scripts (`dev`, `build`, `lint`, `preview`). | React 18, Vite 5, TS 5.5, ECharts, Tailwind |
| `frontend/index.html`, `public/favicon.svg` | HTML shell and favicon. | Root `#root` mount |
| `frontend/vite.config.ts`, `.js`, `.d.ts` | Vite bundler & `/api` proxy configuration. | `@` alias, dev proxy |
| `frontend/tsconfig.json`, `tsconfig.node.json` | TypeScript compiler configuration. | Strict TS settings |
| `frontend/tailwind.config.ts`, `postcss.config.js`, `src/index.css` | Tailwind theme tokens (colors, typography, `.fin-table`). | Design system |
| `frontend/eslint.config.js` | ESLint 9 flat config for TS/React hooks. | Lint rules |
| `frontend/src/main.tsx`, `src/App.tsx`, `src/vite-env.d.ts` | React root mount, context providers, and `react-router-dom` route table. | `App()` |

### 4.2 Types, Utilities, Hooks & Data Layer
| Exact Relative Path | Responsibility | Key Symbols |
|---|---|---|
| `frontend/src/types/index.ts` | Shared domain interfaces (`Quote`, `IndexQuote`, `Holding`, `OrderRecord`, `PortfolioSummary`, `RiskWarning`, `BacktestConfig`, etc.). | All TS domain types |
| `frontend/src/lib/apiClient.ts` | `apiFetch()` wrapper, Bearer token `localStorage` persistence, error extraction. | `apiFetch`, `getStoredToken`, `storeToken`, `clearToken` |
| `frontend/src/lib/analytics.ts` | Client-side performance stats, position contribution, concentration & warning deduplication (`mergeRiskWarnings`). | `computePerformanceAnalytics`, `computeConcentration`, `mergeRiskWarnings` |
| `frontend/src/lib/scenario.ts` | Client-side fallback scenario helpers. | Scenario helper functions |
| `frontend/src/lib/csv.ts` | CSV export utility for tables/reports. | `downloadCsv()` |
| `frontend/src/lib/utils.ts` | `cn()`, `formatCurrency()`, `formatPercent()`, `formatNumber()`. | Formatting utilities |
| `frontend/src/hooks/useAsync.ts` | Generic async data-fetching hook with loading/error/data state. | `useAsync()` |
| `frontend/src/data/instruments.ts` | Static NSE instrument metadata list (50 instruments). | `INSTRUMENTS` |
| `frontend/src/data/mockData.ts` | Synthetic fallback quotes, index quotes, risk warnings, and OHLC generator (used **only** in `SYNTHETIC` / unauthenticated mode). | `QUOTES`, `INDEX_QUOTES`, `generateOhlcHistory` |
| `frontend/src/data/store.ts` | Client-side `sessionStore` (`localStorage`) for watchlists and unauthenticated `SYNTHETIC` fallback. | `sessionStore`, `computeSummary` |
| `frontend/src/services/api.ts` | Typed service layer (`AuthApi`, `MarketApi`, `PortfolioApi`, `WatchlistApi`, `OrdersApi`, `AnalyticsApi`) with strict `LIVE`-mode guards. | All REST API adapters |
| `frontend/src/services/backtestApi.ts` | Adapter for `POST /api/v1/backtest`; throws `BacktestUnavailableError` when endpoint is absent rather than fabricating results. | `BacktestApi`, `BacktestUnavailableError` |

### 4.3 Context Providers (`frontend/src/context/`)
| Exact Relative Path | Responsibility | Key Symbols |
|---|---|---|
| `AuthContext.tsx` | Manages auth state, setup check, login, logout, user profile. | `AuthProvider`, `useAuth()` |
| `TradingContext.tsx` | Connects `/ws/quotes`, polls `live-status`, triggers synthetic ticks only when not `LIVE`, refreshes portfolio/orders/trades. | `TradingProvider`, `useTrading()` |
| `WatchlistContext.tsx` | Manages watchlists CRUD via `WatchlistApi`. | `WatchlistProvider`, `useWatchlists()` |
| `PreferencesContext.tsx` | Persists local UI/trading/market-data preferences. | `PreferencesProvider`, `usePreferences()` |

### 4.4 Pages (`frontend/src/pages/`)
| Exact Relative Path | Responsibility |
|---|---|
| `SetupPage.tsx` | First-launch account & initial capital setup form (`/setup`). |
| `LoginPage.tsx` | User authentication form (`/login`). |
| `DashboardPage.tsx` | Main terminal overview: risk warnings, `IndicesStrip`, portfolio cards, `PortfolioChart`, `MarketBreadth`, `GainersLosers`, `SectorPerformance`, `WatchlistWidget`, `RecentTransactions`. |
| `MarketsPage.tsx` | `IndicesStrip`, `MarketBreadth`, `SectorPerformanceList`, `GainersLosers`, Most Active & All Instruments `StockTable`. |
| `StockDetailPage.tsx` | Single-instrument quote stats, buy/sell shortcuts, watchlist toggle, and `CandlestickChart` (or explicit unavailable notice in `LIVE` mode). |
| `WatchlistsPage.tsx` | Named watchlist management and live quote tracking. |
| `TradePage.tsx` | Instrument selector, live quote summary, and `OrderTicket` for paper BUY/SELL orders. |
| `PortfolioPage.tsx` | 6 portfolio `MetricCard`s, `PortfolioChart`, `SectorPerformance`, and holdings table (preserving `"—"` for unavailable `dayChangePercent`). |
| `OrdersPage.tsx` | Tabbed `OrdersTable` (with cancel action) and `TradesTable`. |
| `AnalyticsPage.tsx` | `RiskMetricsCards`, `PerformanceStats`, `PortfolioChart`, `SectorPerformance`, `EfficientFrontierChart`, `CorrelationHeatmap`, `ContributionChart`, `RiskPanel`. |
| `ScenarioLabPage.tsx` | Isolated C++ What-If, Stress Test, Rebalance, and Monte Carlo runner (`ScenarioForm` + `ScenarioComparison`). |
| `BacktestingPage.tsx` | Strategy configuration UI calling `BacktestApi.run()`; displays `BacktestUnavailableNotice` when `/api/v1/backtest` is unavailable. |
| `SettingsPage.tsx` | Tabbed Profile, Trading, Market Data, and Application preferences. |
| `PlaceholderPage.tsx` | Reusable placeholder component for unrouted views. |

### 4.5 Components (`frontend/src/components/`)
- **Layout (`layout/`)**: `AppShell.tsx`, `Sidebar.tsx` (independent `PAPER TRADING` + `LIVE / SIMULATED / DISCONNECTED` footer), `Topbar.tsx` (5-state feed status pill + user menu), `ProtectedRoute.tsx`, `navItems.ts`.
- **Dashboard (`dashboard/`)**: `IndicesStrip.tsx` (5 indices + `SIMULATED`-badged `MarketSim 50`), `MetricCard.tsx`, `PortfolioChart.tsx`, `MarketBreadth.tsx`, `GainersLosers.tsx`, `SectorPerformance.tsx`, `WatchlistWidget.tsx`, `RecentTransactions.tsx`.
- **Markets (`markets/`)**: `StockTable.tsx`, `SectorPerformanceList.tsx`.
- **Trading & Orders (`trading/`, `orders/`)**: `OrderTicket.tsx`, `OrdersTable.tsx`, `TradesTable.tsx`.
- **Analytics & Charts (`analytics/`, `charts/`)**: `RiskMetricsCards.tsx`, `PerformanceStats.tsx`, `ContributionChart.tsx`, `RiskPanel.tsx`, `EfficientFrontierChart.tsx`, `CorrelationHeatmap.tsx`, `CandlestickChart.tsx`.
- **Scenario & Backtesting (`scenario/`, `backtesting/`)**: `ScenarioForm.tsx`, `ScenarioComparison.tsx`, `BacktestConfigForm.tsx`, `BacktestResults.tsx`, `BacktestUnavailableNotice.tsx`.
- **Settings & UI Primitives (`settings/`, `ui/`)**: `ProfileSection.tsx`, `TradingPreferencesSection.tsx`, `MarketDataPreferencesSection.tsx`, `ApplicationPreferencesSection.tsx`, plus Radix-wrapped UI primitives (`badge.tsx`, `button.tsx`, `card.tsx`, `dialog.tsx`, `input.tsx`, `label.tsx`, `tabs.tsx`, `toast.tsx`).

---

## 5. Tests (`TESTS/`), Legacy Console/Qt6 UI (`UI/`, `GUI/`) & Repo Docs

- **Backend CMake Test Suites (`TESTS/`)**:
  - `market_data_tests.cpp`, `analytics_tests.cpp`, `hardening_tests.cpp`, `phase2b_tests.cpp`, `acceptance_gap_tests.cpp`, `db_smoke_tests.cpp`, `http_api_tests.cpp`, `angelone_auth_test.cpp`.
- **Core Engine Historical Tests (`TESTS/`)**:
  - `Phase3tests.cpp`, `phase3integrationtests.cpp`, `phase3stoptests.cpp`, `phase4tests.cpp`, `phase5portfoliotests.cpp`.
- **Legacy Console UI (`UI/`)**: `menu.h`, `menu.cpp` (terminal menu interface for `marketsim.exe`).
- **Legacy Qt 6 Desktop GUI (`GUI/`)**: `guimain.cpp`, `mainwindow.*`, `appcontext.*`, `dashboardpage.*`, `marketpage.*`, `stockdetailpage.*`, `TradingPage.*`, `PortfolioPage.*`, `RiskPage.*`, `chartspage.*`, `chartwidgets.*`, `backtestpage.*`, `replaypage.*`, `datasetselector.*`, `metriccard.h`, `placeholderpage.h`, `theme.h`, `Format.h`, `uihelpers.h`.
- **Repository Notes & Docs**: `README.md`, `README_FOR_OWNER.md`, `PROJECT_OVERVIEW.md`, `PROJECT_CONTEXT.md`, `ARCHITECTURE.md`, `CURRENT_STATE.md`, `DECISIONS.md`, `PHASE_HISTORY.md`, `REST_API.md`, `ROADMAP.md`, `AI_HANDOFF.md`, `ANTIGRAVITY_START_PROMPT.md`, `STAGE4_MERGE_NOTES.md`, `STAGE5_INTEGRATION_NOTES.md`, `frontend/README.md`, `frontend/FIXES_APPLIED.md`, `frontend/INTEGRATION_NOTES.md`, `frontend/LINT_FIXES.md`.
