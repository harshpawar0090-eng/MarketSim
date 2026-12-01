# MarketSim REST API Specification & Audit

**Document version:** 1.0.0
**Backend:** C++17 (`cpp-httplib` + SQLite 3.54.1 amalgamation)
**Default Server Base URL:** `http://127.0.0.1:8080` (or `http://localhost:8080`)
**Frontend Client:** React 18 + TypeScript + Vite + Tailwind CSS
**Target Environment:** Local single-user paper trading

---

## 1. Overview & Architecture

MarketSim provides a persistent REST API for authentication, market data browsing, trading operations, portfolio accounting, and ledger auditing.

### Key Architectural Characteristics
- **Single-User Local Model:** One user account is configured on first launch via `/api/v1/auth/setup`. No public user registration or multi-tenant sprawl.
- **Secure Authentication:**
  - Password hashing: PBKDF2-HMAC-SHA256 with **600,000 iterations** via Windows BCrypt (`pbkdf2-sha256$600000$<salt>$<hash>`).
  - Session tokens: 64-character random hex token returned only once on login.
  - Hashed token persistence: Database stores `SHA-256(raw_token)` as primary key in `sessions.token_hash`. Plaintext tokens are never stored on disk.
  - Header format: `Authorization: Bearer <64-char-hex-token>`
- **Durability & Consistency:**
  - SQLite WAL mode with `PRAGMA synchronous = FULL`.
  - Atomic persistence (`persistExecution`): Order insertion, fill records, cash ledger entries, and position updates commit within a single ACID transaction.
  - In-memory reconciliation: In case of persistence failure, `AppState::reloadPortfolio()` automatically resynchronizes the in-memory engine and portfolio with durable database state.
- **CORS Support:** Full support for `OPTIONS` preflight, `Access-Control-Allow-Origin: *`, `Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS`, `Access-Control-Allow-Headers: Content-Type, Authorization`.

---

## 2. Endpoint Catalog

### 2.1 System & Health

#### `GET /api/v1/health` (and `/api/health`)
- **Auth:** None
- **Description:** Health check and server status.
- **Response `200 OK`:**
```json
{
  "status": "ok",
  "version": "1.0.0",
  "service": "marketsim-backend",
  "setup_complete": true
}
```

---

### 2.2 Authentication & User Setup

#### `GET /api/v1/auth/setup-status`
- **Auth:** None
- **Description:** Checks if initial single-user account has already been set up.
- **Response `200 OK`:**
```json
{
  "setup_complete": true
}
```

#### `POST /api/v1/auth/setup`
- **Auth:** None
- **Description:** First-time application setup: creates administrator user, portfolio account, and allocates virtual capital.
- **Request Body:**
```json
{
  "username": "trader",
  "email": "trader@example.com",
  "password": "Password123!",
  "initial_capital_inr": 100000.0
}
```
- **Response `201 Created`:**
```json
{
  "status": "ok",
  "message": "Account created successfully",
  "token": "4a7b2c9d...",
  "expires_at": 1731500000,
  "user": {
    "id": 1,
    "username": "trader",
    "email": "trader@example.com"
  }
}
```
- **Errors:**
  - `400 Bad Request`: Invalid username, password < 8 characters, or non-positive capital.
  - `409 Conflict`: User already exists (`{"error":"conflict","message":"Application user already exists"}`).

#### `POST /api/v1/auth/login`
- **Auth:** None
- **Description:** Authenticates user credentials and issues a cryptographic session token. Automatically migrates legacy 100k-iteration password hashes to 600k iterations.
- **Request Body:**
```json
{
  "username": "trader",
  "password": "Password123!"
}
```
- **Response `200 OK`:**
```json
{
  "token": "4a7b2c9d...",
  "expires_at": 1731500000,
  "user": {
    "id": 1,
    "username": "trader"
  }
}
```
- **Errors:**
  - `400 Bad Request`: Missing username or password.
  - `401 Unauthorized`: Invalid credentials (`{"error":"unauthorized","message":"Invalid username or password"}`).

#### `POST /api/v1/auth/logout`
- **Auth:** Bearer Token
- **Description:** Revokes the session by deleting the token hash from `sessions`.
- **Response `200 OK`:**
```json
{
  "status": "ok",
  "message": "Logged out successfully"
}
```

#### `GET /api/v1/auth/me`
- **Auth:** Bearer Token
- **Description:** Returns profile metadata for the authenticated user.
- **Response `200 OK`:**
```json
{
  "id": 1,
  "username": "trader",
  "email": "trader@example.com",
  "created_at": 1731450000,
  "is_active": true
}
```

---

### 2.3 Account Management

#### `GET /api/v1/account`
- **Auth:** Bearer Token
- **Description:** Returns account identity, virtual capital baseline, and creation timestamp.
- **Response `200 OK`:**
```json
{
  "account_id": 1,
  "user_id": 1,
  "account_name": "trader's Portfolio",
  "currency": "INR",
  "initial_capital_inr": "100000.00",
  "created_at": 1731450000
}
```

---

### 2.4 Market Data

#### `GET /api/v1/market/stocks`
- **Auth:** None
- **Description:** Returns live quotes for all tradable instruments in the market registry.
- **Response `200 OK`:**
```json
[
  {
    "symbol": "NOVA",
    "name": "Nova Technologies",
    "sector": "Technology",
    "exchange": "NSE",
    "ltp": 150.00,
    "prev_close": 150.00,
    "change": 0.00,
    "change_percent": 0.00,
    "bid": 150.00,
    "ask": 150.00,
    "volume": 0,
    "day_high_52": 150.00,
    "day_low_52": 150.00
  }
]
```

#### `GET /api/v1/market/stocks/{symbol}`
- **Auth:** None
- **Description:** Returns quote details and OHLC price bars for a specific instrument.
- **Response `200 OK`:**
```json
{
  "symbol": "NOVA",
  "name": "Nova Technologies",
  "sector": "Technology",
  "exchange": "NSE",
  "ltp": 150.00,
  "prev_close": 150.00,
  "change": 0.00,
  "change_percent": 0.00,
  "bid": 150.00,
  "ask": 150.00,
  "volume": 0,
  "day_high_52": 150.00,
  "day_low_52": 150.00
}
```
- **Errors:**
  - `404 Not Found`: Symbol not found in market registry.

#### `GET /api/v1/market/index`
- **Auth:** None
- **Description:** Returns the MarketSim 50 benchmark index quote.
- **Response `200 OK`:**
```json
{
  "code": "MARKETSIM50",
  "name": "MarketSim 50",
  "value": 1000.00,
  "change": 0.00,
  "change_percent": 0.00,
  "day_high": 1000.00,
  "day_low": 1000.00
}
```

#### `POST /api/v1/market/tick`
- **Auth:** Bearer Token
- **Description:** Advances simulated market clock by one step, quotes new prices via `PriceEngine`, re-centres market maker liquidity, processes resting stop order triggers, and executes forced liquidation checks.
- **Safety Restriction in LIVE Mode:** If the market data mode is set to `LIVE`, synthetic tick generation is strictly rejected with `400 Bad Request` (`{"error":"invalid_mode","message":"Synthetic tick generation is disabled in LIVE market data mode"}`).
- **Response `200 OK` (when mode is SYNTHETIC):**
```json
{
  "status": "ok",
  "tick_count": 1
}
```

#### `GET /api/v1/market/session`
- **Auth:** None
- **Description:** Returns the current Indian National Stock Exchange (NSE) session state based on Indian Standard Time (UTC+05:30).
- **Session States:**
  - `PRE_OPEN`: 09:00 - 09:15 IST (order collection & equilibrium discovery; order entry allowed).
  - `OPEN`: 09:15 - 15:30 IST (continuous normal trading session).
  - `CLOSED`: 15:30 - 09:00 IST next trading day (post-close/after-market).
  - `HOLIDAY`: Weekends (Saturday, Sunday) and declared NSE holidays.
- **Response `200 OK`:**
```json
{
  "state": "OPEN",
  "exchange": "NSE",
  "is_continuous_trading": true,
  "is_trading_allowed": true,
  "data_mode": "SYNTHETIC"
}
```

#### `GET /api/v1/market/mode`
- **Auth:** None
- **Description:** Returns the active market data ingestion mode (`SYNTHETIC`, `LIVE`, `HISTORICAL`).
- **Response `200 OK`:**
```json
{
  "mode": "SYNTHETIC"
}
```

#### `POST /api/v1/market/mode`
- **Auth:** Bearer Token
- **Description:** Switches the active market data mode. In `LIVE` mode, synthetic tick generation via `POST /api/v1/market/tick` is blocked.
- **Request Body:**
```json
{
  "mode": "LIVE"
}
```
- **Response `200 OK`:**
```json
{
  "status": "ok",
  "mode": "LIVE"
}
```

---

### 2.4b Real-Time WebSocket Streaming

#### `WS /ws/quotes` (and `/api/v1/ws/quotes`)
- **Protocol:** WebSocket (RFC 6455)
- **Description:** Bi-directional real-time feed streaming normalized market data quotes directly to React clients.
- **Client Messages (Inbound):**
  - Subscribe: `{"action":"subscribe", "symbol":"RELIANCE"}`
  - Unsubscribe: `{"action":"unsubscribe", "symbol":"RELIANCE"}`
  - Ping / Keep-alive: `{"action":"ping"}` -> Server replies with `{"type":"pong"}`
- **Server Messages (Outbound):**
```json
{
  "type": "quote",
  "symbol": "RELIANCE",
  "exchange": "NSE",
  "ltp": 2985.50,
  "prevClose": 2940.00,
  "change": 45.50,
  "percentChange": 1.5476,
  "open": 2950.00,
  "high": 2990.00,
  "low": 2945.00,
  "close": 2985.50,
  "bid": 2985.00,
  "ask": 2986.00,
  "volume": 2500000,
  "turnover": 7463750000.0,
  "timestamp": 1731654000,
  "isStale": false
}
```

---

### 2.5 Portfolio & Holdings

#### `GET /api/v1/portfolio/summary`
- **Auth:** Bearer Token
- **Description:** Financial valuation of the current portfolio (cash, equities, realised/unrealised P&L).
- **Response `200 OK`:**
```json
{
  "cash_inr": "98500.00",
  "market_value_inr": "1500.00",
  "total_portfolio_value_inr": "100000.00",
  "realised_pnl_inr": "0.00",
  "unrealised_pnl_inr": "0.00",
  "holdings_count": 1
}
```

#### `GET /api/v1/portfolio/holdings`
- **Auth:** Bearer Token
- **Description:** Open positions breakdown (long and short positions).
- **Response `200 OK`:**
```json
[
  {
    "symbol": "NOVA",
    "quantity": 10,
    "avg_cost_inr": "150.00",
    "current_price_inr": "150.00",
    "market_value_inr": "1500.00",
    "unrealised_pnl_inr": "0.00",
    "is_short": false
  }
]
```

#### `GET /api/v1/portfolio/ledger`
- **Auth:** Bearer Token
- **Parameters:** `limit` (default: 50), `offset` (default: 0)
- **Description:** Append-only financial cash ledger events.
- **Response `200 OK`:**
```json
[
  {
    "id": 1,
    "entry_type": "INITIAL_CAPITAL",
    "amount_inr": "100000.00",
    "balance_after_inr": "100000.00",
    "reference_id": "",
    "description": "Initial capital",
    "created_at": 1731450000
  }
]
```

---

### 2.6 Orders & Execution

#### `GET /api/v1/orders`
- **Auth:** Bearer Token
- **Parameters:** `status` (optional: `ACCEPTED`, `PARTIAL`, `FILLED`, `CANCELLED`, `REJECTED`, `PENDING`)
- **Description:** Fetches order audit records.
- **Response `200 OK`:**
```json
[
  {
    "order_id": "461",
    "symbol": "NOVA",
    "side": "BUY",
    "order_type": "LIMIT",
    "status": "ACCEPTED",
    "requested_qty": 10,
    "filled_qty": 0,
    "remaining_qty": 10,
    "limit_price_inr": "145.00",
    "trigger_price_inr": null,
    "avg_fill_price_inr": null,
    "submitted_at": 1731450000,
    "updated_at": 1731450000
  }
]
```

#### `POST /api/v1/orders`
- **Auth:** Bearer Token
- **Description:** Submits a paper order to the risk manager and execution service.
- **Supported Order Types:**
  - `MARKET`: Immediate execution against top-of-book liquidity.
  - `LIMIT`: Executed when prices cross; remaining quantity rests in order book.
  - `STOP`: Pending stop order waiting for market trigger price.
  - `STOP_LOSS`: Protects an existing long position.
  - `TAKE_PROFIT`: Profit-taking sell order for held shares.
  - `STOP_LIMIT`: Stop order with limit price on trigger.
- **Request Body:**
```json
{
  "symbol": "NOVA",
  "side": "BUY",
  "order_type": "LIMIT",
  "quantity": 10,
  "limit_price_inr": 145.00,
  "trigger_price_inr": null,
  "idempotency_key": "user-uuid-1234"
}
```
- **Response `201 Created`:**
```json
{
  "status": "ok",
  "order_id": "461",
  "order_status": "ACCEPTED",
  "requested_qty": 10,
  "filled_qty": 0,
  "remaining_qty": 10,
  "avg_fill_price_inr": "0.00",
  "fills_count": 0
}
```
- **Errors:**
  - `400 Bad Request`: Validation failure or `OrderRejectedError` (e.g. insufficient funds, oversell).
  - `409 Conflict`: Duplicate idempotency key.

#### `DELETE /api/v1/orders/{id}`
- **Auth:** Bearer Token
- **Description:** Cancels an active resting limit order or waiting stop order. Releases reserved cash or reserved shares immediately.
- **Response `200 OK`:**
```json
{
  "status": "ok",
  "message": "Order cancelled",
  "order_id": "461"
}
```
- **Errors:**
  - `400 Bad Request`: Order is not active or cannot be cancelled.
  - `404 Not Found`: Order not found.

---

### 2.7 Trades & Fills

#### `GET /api/v1/trades`
- **Auth:** Bearer Token
- **Description:** Chronological log of executed fills for the user's account.
- **Response `200 OK`:**
```json
[
  {
    "fill_id": "461",
    "order_id": "461",
    "symbol": "NOVA",
    "side": "BUY",
    "quantity": 10,
    "price_inr": "150.00",
    "value_inr": "1500.00",
    "executed_at": 1731450000
  }
]
```

---

### 2.8 Quantitative Analytics & What-If Simulation

#### `GET /api/v1/analytics/overview`
- **Auth:** Bearer Token
- **Description:** Portfolio overview metrics (cash, equity, invested amount, returns, positions count).

#### `GET /api/v1/analytics/risk-metrics`
- **Auth:** Bearer Token
- **Description:** Value-at-Risk (95%/99%), Conditional VaR (95%/99%), annualized Sharpe ratio, Sortino downside deviation ratio, annualized volatility, and drawdown analytics from snapshot history. Returns explicit `available: false` when snapshot history < 10.

#### `GET /api/v1/analytics/allocation`
- **Auth:** Bearer Token
- **Description:** Sector breakdown, Herfindahl concentration index, effective position count, and position exposure percentages.

#### `GET /api/v1/analytics/performance`
- **Auth:** Bearer Token
- **Description:** Realized and unrealized P&L audit breakdown.

#### `POST /api/v1/analytics/whatif`
- **Auth:** Bearer Token
- **Description:** Hypothetical multi-trade sequence simulation. Evaluates portfolio equity, cash, and position deltas without modifying real account state.
- **Request Body:**
```json
{
  "trades": [
    {"symbol": "RELIANCE", "side": "BUY", "qty": 10, "price": 2885.0},
    {"symbol": "TCS", "side": "SELL", "qty": 5, "price": 3800.0}
  ]
}
```

#### `POST /api/v1/analytics/stress-test`
- **Auth:** Bearer Token
- **Description:** Simulates price shocks on individual stocks, entire sectors, or market-wide without mutating real state.
- **Request Body:**
```json
{
  "shocks": [
    {"symbol": "RELIANCE", "pct": -20.0},
    {"sector": "Technology", "pct": -15.0},
    {"pct": -10.0}
  ]
}
```

#### `POST /api/v1/analytics/rebalance`
- **Auth:** Bearer Token
- **Description:** Target-weight rebalancing simulation. Computes suggested BUY/SELL orders and estimated transaction costs/taxes.
- **Request Body:**
```json
{
  "targets": {
    "RELIANCE": 40.0,
    "TCS": 30.0,
    "INFY": 30.0
  }
}
```

#### `POST /api/v1/analytics/montecarlo`
- **Auth:** Bearer Token
- **Description:** Geometric Brownian Motion (GBM) simulation returning p5, p25, p50, p75, p95 percentile paths and horizon VaR.
- **Request Body:**
```json
{
  "simulations": 1000,
  "days": 252,
  "confidence": 0.95
}
```

#### `GET /api/v1/analytics/efficient-frontier` & `POST /api/v1/analytics/efficient-frontier`
- **Auth:** Bearer Token
- **Description:** Markowitz mean-variance optimization returning the efficient boundary, Minimum Variance Portfolio, and Maximum Sharpe Tangency Portfolio.

#### `GET /api/v1/analytics/correlation`
- **Auth:** Bearer Token
- **Description:** Historical correlation matrix across active holdings. Returns explicit `available: false` when tick series is pending.

---

## 3. Frontend Integration Mapping

The React frontend (`frontend/src/services/api.ts`) communicates with this API seamlessly:
| Frontend Interface | Backend REST Endpoint | Notes |
|---|---|---|
| `AuthApi.login()` | `POST /api/v1/auth/login` | Stores 64-char token in session |
| `AuthApi.logout()` | `POST /api/v1/auth/logout` | Revokes token on backend |
| `MarketApi.getQuotes()` | `GET /api/v1/market/stocks` | Maps numeric quotes to `Quote` model |
| `MarketApi.getQuote()` | `GET /api/v1/market/stocks/:symbol` | Fetches instrument quote details |
| `MarketApi.getIndices()` | `GET /api/v1/market/index` | MarketSim 50 index calculation |
| `MarketApi.advanceSyntheticMarket()` | `POST /api/v1/market/tick` | Drives simulation tick & trigger engine |
| `PortfolioApi.getSummary()` | `GET /api/v1/portfolio/summary` | Maps INR formatted strings to `PortfolioSummary` |
| `PortfolioApi.getHoldings()` | `GET /api/v1/portfolio/holdings` | Maps holdings & P&L to `Holding[]` |
| `OrdersApi.getOrders()` | `GET /api/v1/orders` | Maps backend orders to `OrderRecord[]` |
| `OrdersApi.placeOrder()` | `POST /api/v1/orders` | Dispatches orders atomically |
| `OrdersApi.cancelOrder()` | `DELETE /api/v1/orders/:id` | Cancels order and releases reservations |
| `OrdersApi.getTrades()` | `GET /api/v1/trades` | Maps execution fills to `TradeRecord[]` |
| `AnalyticsApi.getRiskMetrics()` | `GET /api/v1/analytics/risk-metrics` | VaR, CVaR, Sharpe, Sortino, Drawdown |
| `AnalyticsApi.getAllocation()` | `GET /api/v1/analytics/allocation` | Sector allocation & Herfindahl concentration |
| `AnalyticsApi.runWhatIf()` | `POST /api/v1/analytics/whatif` | Isolated multi-trade hypothetical impact |
| `AnalyticsApi.runStressTest()` | `POST /api/v1/analytics/stress-test` | Stock, sector & market price shocks |
| `AnalyticsApi.runRebalance()` | `POST /api/v1/analytics/rebalance` | Target weight rebalancing & cost estimation |
| `AnalyticsApi.runMonteCarlo()` | `POST /api/v1/analytics/montecarlo` | GBM percentile paths & horizon VaR |
| `AnalyticsApi.getEfficientFrontier()` | `GET/POST /api/v1/analytics/efficient-frontier` | Markowitz mean-variance frontier & tangency |
| `AnalyticsApi.getCorrelation()` | `GET /api/v1/analytics/correlation` | Asset correlation matrix status |
