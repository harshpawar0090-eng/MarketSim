# MarketSim — Detailed System Workflows

## Workflow 1: Application Startup
1. **Launch**: User runs `.\start-marketsim.ps1` (or runs `marketsim_backend.exe` directly). `start-marketsim.ps1` reads `.env` line-by-line into `Process`-scoped environment variables without printing secret values.
2. **Database Initialization**: `server_main.cpp` instantiates `AppState` and calls `app.initialize()`. `db_config.cpp` resolves `data/marketsim.db` (or `MARKETSIM_DB_PATH`). SQLite opens in `WAL` mode with `synchronous=FULL` and `foreign_keys=ON`.
3. **Schema Migrations**: `Schema::applyMigrations()` advances `PRAGMA user_version` through `v1 -> v2 -> v3` and seeds `nse_instruments` (20 NSE equities, 5 NSE/BSE indices, 3 simulation compatibility symbols).
4. **Market & Live Feed Setup**: `createSeededMarket()` seeds the in-memory `Market` and `MarketIndex` (`MarketSim 50`). `AppState` registers active `nse_instruments`, wires `QuotePipeline -> WebSocketBroadcaster`, subscribes all 28 instruments on `AngelOneSmartAPIProvider`, and calls `tryStartFromEnv()`.
   - If all 4 Angel One env vars are present: `dataMode_ = LIVE` and background connection starts.
   - Otherwise: `dataMode_ = SYNTHETIC`.
5. **State Restoration**: If `app_user` exists (`isSetupComplete()`), `AppState` loads `account`, initializes `Portfolio` with initial capital, replays all `fills` chronologically via `PortfolioService::restorePortfolio()`, records an initial `PortfolioIntelligence` snapshot, and restores open `LIMIT`/`STOP` orders into `ExecutionService` via `EngineRestoration`.
6. **HTTP/WS Bind**: `cpp-httplib` binds `127.0.0.1:8080` (configurable via `MARKETSIM_HOST` / `MARKETSIM_PORT`), registers all `/api/v1/*` routes and `/ws/quotes`, and begins listening.

---

## Workflow 2: User Registration and Login
1. **Setup Check**: On frontend load, `AuthContext` checks `GET /api/v1/auth/setup-status`. If `setup_complete === false`, the user is routed to `SetupPage.tsx`.
2. **Registration (`POST /api/v1/auth/setup`)**: User submits `username`, `email`, `password`, and `initial_capital_inr`. `AppState::setupAccount()` hashes the password with PBKDF2-SHA256 (`600,000` iterations, 16-byte random salt), creates `app_user` (`id = 1`), creates `account` (`id = 1`), writes an `INITIAL_DEPOSIT` entry in `cash_ledger`, initializes the in-memory trading engine, and returns a 64-char hex session token.
3. **Login (`POST /api/v1/auth/login`)**: `AuthService::login()` verifies the password in constant time. If the stored hash uses the legacy `100,000`-iteration format, it transparently re-hashes at `600,000` iterations. A new 64-char hex token is generated via `BCryptGenRandom`; only `SHA-256(token)` is stored in `sessions`.
4. **Protected Requests**: React attaches `Authorization: Bearer <token>` via `apiClient.ts`. `session_middleware.h` hashes the incoming token and validates it against `sessions` (`revoked = 0` and `expires_at > now`).

---

## Workflow 3: Angel One Authentication
1. **Credential Loading**: `env::loadCredentials()` reads four environment variables:
   - `ANGELONE_API_KEY` (SmartAPI application key)
   - `ANGELONE_CLIENT_CODE` (Angel One client ID)
   - `ANGELONE_PIN` (trading MPIN)
   - `ANGELONE_TOTP_SECRET` (**fixed** Base32-encoded seed from 2FA setup — *not* the 6-digit code)
2. **TOTP Generation**: `totp::generateTotp()` decodes `ANGELONE_TOTP_SECRET` from Base32, computes an 8-byte big-endian time step (`unixTime / 30`), runs HMAC-SHA1 via Windows BCrypt, and extracts a **rotating 6-digit RFC-6238 TOTP code** valid for the current 30-second window.
3. **Network Metadata**: `AngelOneLiveConnection` resolves `X-ClientPublicIP` at runtime via `https://api.ipify.org` and `X-MACAddress` from the active network adapter via Windows `GetAdaptersInfo`.
4. **REST Login**: Sends `POST` to Angel One SmartAPI `loginByPassword` with required headers (`X-PrivateKey`, `X-UserType`, `X-SourceID`, `X-ClientLocalIP`, `X-ClientPublicIP`, `X-MACAddress`) and JSON body `{clientcode, password, totp}`.
5. **Token Extraction**: Parses `jwtToken`, `refreshToken`, and `feedToken` into memory (`AngelOneTokens`). These tokens are **never** written to disk, logged, or returned to the React frontend.

---

## Workflow 4: Live Market Data
1. **SmartStream Connection**: Using `jwtToken`, `apiKey`, `clientCode`, and `feedToken`, `AngelOneLiveConnection` opens `wss://smartapisocket.angelone.in/smart-stream`.
2. **Subscription**: Sends SmartStream JSON subscription payloads grouping tokens by `exchangeType` (`1` = NSE equities + NSE indices, `3` = BSE `SENSEX`). Subscriptions are automatically re-sent on reconnect.
3. **Binary Packet Parsing**: Incoming binary frames are parsed in little-endian format:
   - Common 51-byte header: mode (1B), exchange type (1B), token (25B), sequence (int64), exchange timestamp (int64), LTP (int64 in paise).
   - **LTP mode**: 51 bytes total.
   - **Quote mode**: 123 bytes total (adds LTQ, ATP, volume, total buy/sell qty doubles, open, high, low, close in paise).
   - All paise prices are divided by `100.0` to INR.
4. **Token Resolution & Routing**: `NseInstrumentService` maps `(exchangeType, token)` to symbol (e.g., `2885 -> RELIANCE`, `99926000 -> NIFTY 50`, `99919000 -> SENSEX`).
5. **QuotePipeline & Broadcast**:
   - Validates `ltp > 0`, finite numbers, `high >= low`, `volume >= 0`.
   - Rejects timestamps drifting `> 15s` into the future; marks quotes older than `60s` as stale.
   - Routes index quotes (`isIndex == true`) into `QuotePipeline::liveIndices_` and equity quotes into `Market::applyLiveQuote()` + `ExecutionService::onMarketPriceUpdate()`.
   - `WebSocketBroadcaster` serializes `NormalizedQuote` JSON frames and pushes them to connected React clients on `/ws/quotes`.
6. **Session Awareness**: Outside NSE trading hours (`09:15–15:30 IST`, Mon–Fri, non-holiday), WebSocket remains connected and Topbar displays `LIVE — AWAITING MARKET DATA` without fabricating ticks.

---

## Workflow 5: Paper Trading (Local Execution Only)
> **Important**: MarketSim **never** sends real orders to Angel One or any external broker. All execution occurs locally in C++.

1. **Order Submission**: User submits `BUY` or `SELL` (`MARKET`, `LIMIT`, `STOP`, `STOP_LIMIT`) in `OrderTicket.tsx` -> `POST /api/v1/orders` (with optional `idempotency_key`).
2. **Pre-Trade Risk Validation**: `Broker` -> `ExecutionService` -> `RiskManager::validate()` checks available cash (minus cash reserved by open BUY limits), available unreserved shares (for SELL), short-selling permission, and configured quantity/exposure limits.
3. **Order Matching**:
   - `MatchingEngine` allocates a durable `OrderId` (synced with SQLite `id_sequences`) and matches against the symbol's `OrderBook` (seeded with a 5-level resting liquidity ladder around the current price) using **price-time priority**.
   - `MARKET` orders fill immediately against available depth; any unfilled remainder is cancelled.
   - `LIMIT` orders fill crossing levels and rest any remainder in `OrderBook` (reserving cash or shares).
   - `STOP` / `STOP_LIMIT` orders wait in `ExecutionService` until `onMarketPriceUpdate()` crosses `triggerPrice`.
4. **Atomic Persistence**: `OrderService::persistExecution()` opens a single SQLite `Transaction` and writes: `orders` row -> `fills` rows -> `cash_ledger` debit/credit -> `positions` upsert. On any error, the transaction rolls back cleanly.

---

## Workflow 6: Portfolio Management
1. **Account & Capital**: `Portfolio` tracks `cash_` (unreserved), `holdings_` (longs), `shorts_`, and `history_`. `ExecutionService::reservedCash()` tracks cash locked in open BUY limit orders.
2. **Summary Metrics (`GET /api/v1/portfolio/summary`)**:
   - `invested_cost_inr` = $\sum (\text{qty} \times \text{avgEntryPrice})$
   - `market_value_inr` = $\sum (\text{qty} \times \text{LTP})$
   - `unrealised_pnl_inr` = `market_value_inr - invested_cost_inr`
   - `realised_pnl_inr` = cumulative realized P&L from closing fills
   - `total_portfolio_value_inr` = `cash + reserved_cash + market_value_inr`
3. **Holdings & Allocation**: `GET /api/v1/portfolio/holdings` returns per-symbol average cost, current LTP, market value, and unrealized P&L; React enriches `dayChangePercent` from `/api/v1/market/stocks` only when `has_live_quote` is true (preserving `null` / `"—"` otherwise). `GET /api/v1/analytics/allocation` supplies sector breakdown and concentration warnings.

---

## Workflow 7: Portfolio Analytics
1. **Snapshot Accumulation**: `PortfolioIntelligence::recordSnapshot()` records timestamped equity and unrealized P&L snapshots on startup and after executions.
2. **Risk Metrics (`GET /api/v1/analytics/risk-metrics`)**: When `>= 10` snapshots exist, `computeRiskMetrics()` computes daily log-returns, annualized volatility, Sharpe ratio ($R_f = 6.5\%$), Sortino ratio, historical VaR/CVaR (95% & 99%), and peak-to-trough drawdown. When `< 10` snapshots exist, it returns `available: false` with a clear reason.
3. **Optimization & Correlation**: `GET /api/v1/analytics/efficient-frontier` computes `minVariance`, `maxSharpe`, and frontier points; `GET /api/v1/analytics/correlation` explicitly reports unavailable until per-symbol historical time-series storage is added.

---

## Workflow 8: Scenario Lab
1. **Isolation Guarantee**: Every Scenario Lab endpoint (`POST /api/v1/analytics/whatif`, `stress-test`, `rebalance`, `montecarlo`) operates on cloned holdings/cash or read-only `PortfolioIntelligence` history—never mutating `Portfolio`, `Market`, or SQLite.
2. **Modes**:
   - **What-If**: Applies hypothetical BUY/SELL trades and returns before/after cash, equity, and position deltas.
   - **Stress Test**: Applies symbol-level or sector-level percentage price shocks.
   - **Rebalance**: Computes discrete share BUY/SELL trades and `0.03%` estimated transaction cost to reach target portfolio weights.
   - **Monte Carlo**: Runs up to 5,000 Geometric Brownian Motion paths over `days` and returns percentile bands (`p5..p95`) and terminal VaR.

---

## Workflow 9: Historical Backtesting
1. **Core C++ Engine**: `BacktestEngine` takes a `HistoricalDataSet` and `BacktestConfig` (`startingCash`, `commissionPerOrder`, `slippageBps`, `benchmarkSymbol`, `riskConfig`). It constructs its own isolated `Market`, `Portfolio`, `ExecutionService`, and `Broker`.
2. **Replay Loop**: `MarketReplay` steps bar-by-bar through historical timestamps, updating `Market`, invoking `Strategy::onBar()` (`SmaCrossoverStrategy`, `RsiMeanReversionStrategy`, `BuyAndHoldStrategy`), and submitting `OrderIntent`s through the exact same matching engine used in paper trading.
3. **Current Web Status**: In the React web app, `BacktestingPage.tsx` calls `POST /api/v1/backtest`; because `server_main.cpp` does not currently register `/api/v1/backtest`, the UI displays `BacktestUnavailableNotice` instead of fabricating results. The engine is fully runnable via the Qt 6 GUI and `phase4tests`.
