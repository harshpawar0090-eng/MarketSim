# MarketSim — Complete REST & WebSocket API Reference

This document provides the complete technical reference for all REST API endpoints and WebSocket interfaces implemented in the MarketSim C++ backend (`backend/server_main.cpp` and `backend/api/v1/*.h`). Every route, method, parameter, authentication rule, response schema, and error payload has been verified directly against the server source code.

---

## 1. Base URL, CORS, and Transport Conventions

| Property | Value | Source |
|---|---|---|
| **Default Bind Address** | `http://127.0.0.1:8080` | `backend/server_main.cpp` (`MARKETSIM_HOST`, `MARKETSIM_PORT`) |
| **Vite Dev Proxy** | `/api/*` → `http://localhost:8080` | `frontend/vite.config.ts` |
| **Content-Type** | `application/json` | All REST handlers |
| **Authentication** | `Authorization: Bearer <64-char-hex-token>` | `backend/auth/session_middleware.h` |
| **CORS Headers** | `Access-Control-Allow-Origin: *`<br>`Access-Control-Allow-Methods: GET, POST, PUT, DELETE, OPTIONS`<br>`Access-Control-Allow-Headers: Content-Type, Authorization` | `backend/server_main.cpp` |
| **Monetary Format** | String-formatted decimal INR (e.g. `"100000.00"`) for account/portfolio/orders/trades; numeric `double` for market quotes & analytics | `backend/api/json_utils.h` |
| **404 Fallback** | `{"error":"not_found","path":"<req.path>"}` | `backend/server_main.cpp` |

---

## 2. Endpoint Index

| Category | Method | Path | Auth | Handler File |
|---|---|---|---|---|
| **Health** | `GET` | `/api/health` | No | `backend/api/health_handler.h` |
| **Health** | `GET` | `/api/v1/health` | No | `backend/api/health_handler.h` |
| **Auth** | `GET` | `/api/v1/auth/setup-status` | No | `backend/api/v1/auth_handler.h` |
| **Auth** | `POST` | `/api/v1/auth/setup` | No | `backend/api/v1/auth_handler.h` |
| **Auth** | `POST` | `/api/v1/auth/login` | No | `backend/api/v1/auth_handler.h` |
| **Auth** | `POST` | `/api/v1/auth/logout` | Bearer | `backend/api/v1/auth_handler.h` |
| **Auth** | `GET` | `/api/v1/auth/me` | Bearer | `backend/api/v1/auth_handler.h` |
| **Account** | `GET` | `/api/v1/account` | Bearer | `backend/api/v1/account_handler.h` |
| **Portfolio** | `GET` | `/api/v1/portfolio/summary` | Bearer | `backend/api/v1/portfolio_handler.h` |
| **Portfolio** | `GET` | `/api/v1/portfolio/history` | Bearer | `backend/api/v1/portfolio_handler.h` |
| **Portfolio** | `GET` | `/api/v1/portfolio/holdings` | Bearer | `backend/api/v1/portfolio_handler.h` |
| **Portfolio** | `GET` | `/api/v1/portfolio/ledger` | Bearer | `backend/api/v1/portfolio_handler.h` |
| **Orders** | `GET` | `/api/v1/orders` | Bearer | `backend/api/v1/orders_handler.h` |
| **Orders** | `POST` | `/api/v1/orders` | Bearer | `backend/api/v1/orders_handler.h` |
| **Orders** | `DELETE` | `/api/v1/orders/{id}` | Bearer | `backend/api/v1/orders_handler.h` |
| **Trades** | `GET` | `/api/v1/trades` | Bearer | `backend/api/v1/trades_handler.h` |
| **Market** | `GET` | `/api/v1/market/stocks` | No | `backend/api/v1/market_handler.h` |
| **Market** | `GET` | `/api/v1/market/stocks/:symbol` | No | `backend/api/v1/market_handler.h` |
| **Market** | `GET` | `/api/v1/market/index` | No | `backend/api/v1/market_handler.h` |
| **Market** | `GET` | `/api/v1/market/indices` | No | `backend/api/v1/market_handler.h` |
| **Market** | `POST` | `/api/v1/market/tick` | Bearer | `backend/api/v1/market_handler.h` |
| **Market** | `GET` | `/api/v1/market/session` | No | `backend/api/v1/market_handler.h` |
| **Market** | `GET` | `/api/v1/market/mode` | No | `backend/api/v1/market_handler.h` |
| **Market** | `POST` | `/api/v1/market/mode` | Bearer | `backend/api/v1/market_handler.h` |
| **Market** | `GET` | `/api/v1/market/live-status` | No | `backend/api/v1/market_handler.h` |
| **Market** | `POST` | `/api/v1/market/live/subscribe` | Bearer | `backend/api/v1/market_handler.h` |
| **Analytics** | `GET` | `/api/v1/analytics/overview` | Bearer | `backend/api/v1/analytics_handler.h` |
| **Analytics** | `GET` | `/api/v1/analytics/risk-metrics` | Bearer | `backend/api/v1/analytics_handler.h` |
| **Analytics** | `GET` | `/api/v1/analytics/allocation` | Bearer | `backend/api/v1/analytics_handler.h` |
| **Analytics** | `GET` | `/api/v1/analytics/performance` | Bearer | `backend/api/v1/analytics_handler.h` |
| **Analytics** | `POST` | `/api/v1/analytics/whatif` | Bearer | `backend/api/v1/analytics_handler.h` |
| **Analytics** | `POST` | `/api/v1/analytics/stress-test` | Bearer | `backend/api/v1/analytics_handler.h` |
| **Analytics** | `POST` | `/api/v1/analytics/rebalance` | Bearer | `backend/api/v1/analytics_handler.h` |
| **Analytics** | `POST` | `/api/v1/analytics/montecarlo` | Bearer | `backend/api/v1/analytics_handler.h` |
| **Analytics** | `GET` | `/api/v1/analytics/correlation` | Bearer | `backend/api/v1/analytics_handler.h` |
| **Analytics** | `GET` | `/api/v1/analytics/efficient-frontier` | Bearer | `backend/api/v1/analytics_handler.h` |
| **Analytics** | `POST` | `/api/v1/analytics/efficient-frontier` | Bearer | `backend/api/v1/analytics_handler.h` |
| **WebSocket** | `WS` | `/ws/quotes` & `/api/v1/ws/quotes` | No | `backend/server_main.cpp`, `websocket_broadcaster.cpp` |

> **Note on Backtesting**: `/api/v1/backtest` is **not registered** in `backend/server_main.cpp`. The frontend (`BacktestingPage.tsx` / `services/backtestApi.ts`) displays an unavailable notice when backend backtest routes are absent.

---

## 3. Standard Authentication Errors

All endpoints protected by `auth::requireAuth` (`backend/auth/session_middleware.h`) return HTTP `401 Unauthorized` on failure:

```json
{"error":"unauthorized","message":"Missing or invalid Authorization header"}
```
or:
```json
{"error":"unauthorized","message":"Invalid or expired session token"}
```

---

## 4. Health Endpoints

### `GET /api/health` and `GET /api/v1/health`
- **Auth**: None
- **Response (`200 OK`)**:
```json
{"status":"ok","application":"MarketSim"}
```

---

## 5. Authentication Endpoints (`backend/api/v1/auth_handler.h`)

### `GET /api/v1/auth/setup-status`
Checks whether the single-user account (`app_user.id = 1`) has been initialized.
- **Auth**: None
- **Response (`200 OK`)**:
```json
{"setup_complete":true}
```

### `POST /api/v1/auth/setup`
Creates the single-user account, initializes the virtual trading account, deposits initial capital, and auto-issues a session token.
- **Auth**: None
- **Request Body**:
```json
{
  "username": "trader",
  "email": "trader@example.com",
  "password": "StrongPassword123",
  "initial_capital_inr": 100000.0
}
```
  - `email` defaults to `""`, `initial_capital_inr` defaults to `100000.0`.
- **Validation & Errors**:
  - `400`: Missing/empty `username`, `password` length < 8, or `initial_capital_inr <= 0`.
  - `409 Conflict`: `{"error":"conflict","message":"Application user already exists"}`
  - `500`: `{"error":"server_error","message":"..."}`
- **Response (`201 Created`)**:
```json
{
  "status": "ok",
  "message": "Account created successfully",
  "token": "<64-char-hex-token>",
  "expires_at": 1764500000,
  "user": {
    "id": 1,
    "username": "trader",
    "email": "trader@example.com"
  }
}
```

### `POST /api/v1/auth/login`
Authenticates user credentials with PBKDF2-SHA256 and issues a new 24-hour session token.
- **Auth**: None
- **Request Body**: `{"username": "trader", "password": "StrongPassword123"}`
- **Response (`200 OK`)**:
```json
{
  "token": "<64-char-hex-token>",
  "expires_at": 1764500000,
  "user": { "id": 1, "username": "trader" }
}
```
- **Errors**: `400` (missing fields), `401` (`"Invalid username or password"`).

### `POST /api/v1/auth/logout`
Revokes the bearer session token in SQLite (`sessions.revoked = 1`).
- **Auth**: Bearer token required (`401` if `Authorization` header missing)
- **Response (`200 OK`)**:
```json
{"status":"ok","message":"Logged out successfully"}
```

### `GET /api/v1/auth/me`
Returns the authenticated user's profile.
- **Auth**: Bearer
- **Response (`200 OK`)**:
```json
{
  "id": 1,
  "username": "trader",
  "email": "trader@example.com",
  "created_at": 1764400000,
  "is_active": true
}
```

---

## 6. Account & Portfolio Endpoints

### `GET /api/v1/account` (`backend/api/v1/account_handler.h`)
Returns virtual trading account details and cash breakdown.
- **Auth**: Bearer
- **Response (`200 OK`)**:
```json
{
  "id": 1,
  "user_id": 1,
  "display_name": "My Portfolio",
  "currency": "INR",
  "initial_capital_inr": "100000.00",
  "current_cash_inr": "100000.00",
  "reserved_cash_inr": "0.00",
  "available_cash_inr": "100000.00",
  "created_at": 1764400000
}
```
- **Errors**: `404` if account not found.

### `GET /api/v1/portfolio/summary` (`backend/api/v1/portfolio_handler.h`)
Returns authoritative portfolio valuation computed from in-memory `Portfolio` and `Market` state:
- `invested_cost_inr` = $\sum (\text{quantity} \times \text{avgEntryPrice})$ for long positions
- `market_value_inr` = `PortfolioAnalyzer::totalMarketValue(*port, *mkt)`
- `unrealised_pnl_inr` = `market_value - invested_cost`
- `total_portfolio_value_inr` = `cash + reserved_cash + market_value`
- **Auth**: Bearer
- **Response (`200 OK`)**:
```json
{
  "cash_inr": "75411.70",
  "reserved_cash_inr": "0.00",
  "invested_cost_inr": "24588.30",
  "market_value_inr": "24554.00",
  "total_portfolio_value_inr": "99965.70",
  "realised_pnl_inr": "0.00",
  "unrealised_pnl_inr": "-34.30",
  "holdings_count": 1
}
```

### `GET /api/v1/portfolio/history`
Returns recorded equity snapshots from `PortfolioIntelligence::history()`.
- **Auth**: Bearer
- **Response (`200 OK`)**:
```json
[
  { "date": "2026-11-30", "value": 100000.0, "invested": 100000.0 }
]
```

### `GET /api/v1/portfolio/holdings`
Returns current positions from `PortfolioAnalyzer::holdingsReport()`.
- **Auth**: Bearer
- **Response (`200 OK`)**:
```json
[
  {
    "symbol": "TCS",
    "quantity": 10,
    "avg_cost_inr": "2458.83",
    "current_price_inr": "2455.40",
    "market_value_inr": "24554.00",
    "unrealised_pnl_inr": "-34.30",
    "is_short": false
  }
]
```

### `GET /api/v1/portfolio/ledger`
Returns paginated append-only cash ledger entries.
- **Auth**: Bearer
- **Query Parameters**: `limit` (default `50`), `offset` (default `0`)
- **Response (`200 OK`)**:
```json
[
  {
    "id": 1,
    "entry_type": "INITIAL_DEPOSIT",
    "amount_inr": "100000.00",
    "balance_after_inr": "100000.00",
    "reference_id": "account_setup",
    "description": "Initial virtual capital deposit",
    "created_at": 1764400000
  }
]
```

---

## 7. Orders & Trades Endpoints

### `GET /api/v1/orders` (`backend/api/v1/orders_handler.h`)
- **Auth**: Bearer
- **Query Parameters**: `status` (optional filter, e.g. `OPEN`, `FILLED`, `CANCELLED`)
- **Response (`200 OK`)**: Array of order objects with `order_id`, `symbol`, `side`, `order_type`, `status`, `requested_qty`, `filled_qty`, `remaining_qty`, `limit_price_inr` (nullable), `trigger_price_inr` (nullable), `avg_fill_price_inr` (nullable), `submitted_at`, `updated_at`.

### `POST /api/v1/orders`
Submits a paper order to `Broker`, executes via `ExecutionService`/`MatchingEngine`, and persists order + fills + ledger + position updates atomically in one SQLite `Transaction`.
- **Auth**: Bearer
- **Request Body**:
```json
{
  "symbol": "TCS",
  "side": "BUY",
  "order_type": "LIMIT",
  "quantity": 10,
  "limit_price_inr": 2450.00,
  "trigger_price_inr": null,
  "idempotency_key": "client-uuid-123"
}
```
  - Supported `order_type`: `MARKET` (default), `LIMIT`, `STOP`, `STOP_LOSS`, `TAKE_PROFIT`, `STOP_LIMIT`.
- **Response (`201 Created`)**:
```json
{
  "status": "ok",
  "order_id": "1",
  "order_status": "FILLED",
  "requested_qty": 10,
  "filled_qty": 10,
  "remaining_qty": 0,
  "avg_fill_price_inr": "2455.40",
  "fills_count": 1
}
```
- **Errors**:
  - `400`: Invalid fields, missing `limit_price_inr`/`trigger_price_inr`, unsupported `order_type`, or `order_rejected` (`OrderRejectedError`).
  - `409 Conflict`: `{"error":"duplicate_order","message":"Order with this idempotency key already exists"}`.
  - `500`: Persistence error (triggers `app.reloadPortfolio()` to restore in-memory consistency).

### `DELETE /api/v1/orders/{id}`
Cancels an open resting or stop order (`id` must match `\d+`).
- **Auth**: Bearer
- **Response (`200 OK`)**: `{"status":"ok","message":"Order cancelled","order_id":"1"}`
- **Errors**: `400` (invalid ID or order cannot be cancelled), `404` (order not found).

### `GET /api/v1/trades` (`backend/api/v1/trades_handler.h`)
Returns paginated execution fills.
- **Auth**: Bearer
- **Query Parameters**: `limit` (default `100`), `offset` (default `0`)
- **Response (`200 OK`)**: Array of fill objects (`id`, `fill_id`, `order_id`, `symbol`, `side`, `quantity`, `price_inr`, `total_value_inr`, `filled_at`).

---

## 8. Market Data & Session Endpoints (`backend/api/v1/market_handler.h`)

### `GET /api/v1/market/stocks`
Returns all registered stocks in `Market`.
- **Auth**: None
- **Response (`200 OK`)**: Array of stock objects with `symbol`, `name`, `sector`, `exchange`, `ltp`, `prev_close`, `change`, `change_percent`, `bid`, `ask`, `volume`, `day_high_52`, `day_low_52`, `has_live_quote`, `diagnostic_reason`.

### `GET /api/v1/market/stocks/:symbol`
Returns a single stock quote object, or `404` if unknown.
- **Auth**: None

### `GET /api/v1/market/index`
Returns the internal simulated `MARKETSIM50` benchmark basket index (`is_simulated_benchmark: true`, `has_live_quote: false`).
- **Auth**: None

### `GET /api/v1/market/indices`
Returns an array containing the 5 live NSE/BSE indices (`NIFTY50`, `SENSEX`, `BANKNIFTY`, `NIFTYIT`, `NIFTYMIDCAP`) followed by `MARKETSIM50`.
- In `LIVE` mode, missing quotes return `value: 0.00`, `has_live_quote: false`, and an explanatory `diagnostic_reason` (e.g., exchange closed/holiday/pre-open).
- In non-`LIVE` modes without live ticks, simulated fallback values are provided with `has_live_quote: true`.
- **Auth**: None

### `POST /api/v1/market/tick`
Advances simulated market by one tick and updates `MarketIndex`.
- **Auth**: Bearer
- **Errors**: `400` (`"invalid_mode"`) when `dataMode == LIVE` (synthetic ticks strictly blocked).

### `GET /api/v1/market/session`
Returns current NSE market session state (`PRE_OPEN`, `OPEN`, `CLOSED`, `HOLIDAY`), `is_continuous_trading`, `is_trading_allowed`, and `data_mode`.
- **Auth**: None

### `GET /api/v1/market/mode` and `POST /api/v1/market/mode`
- `GET`: Returns `{"mode":"LIVE"}` (`SYNTHETIC`, `LIVE`, or `HISTORICAL`). No auth.
- `POST`: Sets mode via JSON `{"mode":"LIVE" | "SYNTHETIC" | "HISTORICAL"}`. **Bearer auth required.**

### `GET /api/v1/market/live-status`
Returns Angel One SmartAPI connection status, `provider_status`, `QuotePipeline` counters (`pipeline_total_accepted`, `pipeline_total_ingested`, `pipeline_total_rejected`, `pipeline_total_stale`), subscription counts (`subscribed_symbols_count`, `subscribed_stocks_count`, `subscribed_indices_count`, `resolved_subscriptions_count`), `session_state`, and `diagnostic_reason`.
- **Auth**: None

### `POST /api/v1/market/live/subscribe`
Subscribes to additional NSE symbols on `AngelOneSmartAPIProvider`.
- **Auth**: Bearer
- **Request Body**: `{"symbols": ["RELIANCE", "TCS"]}`
- **Response (`200 OK`)**: `{"status":"ok","subscribed":2}`

---

## 9. Analytics & Simulation Endpoints (`backend/api/v1/analytics_handler.h`)

All analytics endpoints require **Bearer** authentication and synchronize via `app.getMutex()`.

| Method & Path | Purpose | Key Request / Query Params | Key Response Fields |
|---|---|---|---|
| `GET /api/v1/analytics/overview` | Combined portfolio intelligence summary | — | `totalValue`, `cash`, `equity`, `realizedPnL`, `unrealizedPnL`, `sharpeRatio`, `sortinoRatio`, `calmarRatio`, `maxDrawdown`, `annualizedVolatility`, `var95`, `cvar95`, `beta`, `alpha`, `hhi`, `effectivePositions`, `riskWarnings` |
| `GET /api/v1/analytics/risk-metrics` | Detailed risk & concentration metrics | — | `sharpeRatio`, `sortinoRatio`, `calmarRatio`, `maxDrawdown`, `maxDrawdownDuration`, `annualizedVolatility`, `var95`, `cvar95`, `beta`, `alpha`, `hhi`, `effectivePositions`, `warnings` |
| `GET /api/v1/analytics/allocation` | Sector and symbol weight breakdown | — | `totalEquity`, `cashWeight`, `bySector[]`, `bySymbol[]` |
| `GET /api/v1/analytics/performance` | Equity curve and return statistics | — | `snapshots[]`, `totalReturn`, `cagr`, `winRate` |
| `POST /api/v1/analytics/whatif` | What-if hypothetical price shock (`SimulationEngine`) | `{"scenario":"BULL"\|"BEAR"\|"CUSTOM", "percent":10.0, "changes":{"TCS":-5.0}}` | `scenarioName`, `baselineValue`, `hypotheticalValue`, `delta`, `deltaPercent`, `lines[]` |
| `POST /api/v1/analytics/stress-test` | Multi-scenario stress suite (`CRASH`, `CORRECTION`, `SECTOR_SHOCK`, `VOLATILITY_SPIKE`) | `{"preset":"CRASH"}` or custom shocks | `scenarioName`, `baselineValue`, `stressedValue`, `impactInr`, `impactPercent`, `positions[]` |
| `POST /api/v1/analytics/rebalance` | Drift calculation & trade suggestions for target weights | `{"targets":{"TCS":0.5,"RELIANCE":0.5}}` | `totalEquity`, `trades[]` (`symbol`, `action`, `shares`, `estimatedValue`, `currentWeight`, `targetWeight`) |
| `POST /api/v1/analytics/montecarlo` | GBM Monte Carlo portfolio projection (50–10,000 sims, 5–2520 days) | `{"numSimulations":1000,"horizonDays":252,"expectedAnnualReturn":0.12,"annualVolatility":0.18,"seed":42}` | `meanTerminalValue`, `medianTerminalValue`, `p5`, `p25`, `p75`, `p95`, `probabilityOfLoss`, `fanChart[]` |
| `GET /api/v1/analytics/correlation` | Pairwise asset correlation matrix | — | Currently returns `{"available":false,"reason":"...","symbols":[],"matrix":[]}` (no per-symbol historical time series) |
| `GET /api/v1/analytics/efficient-frontier` | Markowitz frontier using current portfolio symbols | — | `points[]` (`returnPct`, `volatilityPct`, `sharpe`, `weights`), `minVariance`, `maxSharpe`, `currentPortfolio` |
| `POST /api/v1/analytics/efficient-frontier` | Markowitz frontier for custom symbol list | `{"symbols":["RELIANCE","TCS","INFY"],"points":25}` | Same as `GET` |

---

## 10. WebSocket Interface (`/ws/quotes` & `/api/v1/ws/quotes`)

Implemented in `backend/server_main.cpp` and `backend/market_data/websocket_broadcaster.cpp`.

### Connection & Subscription Protocol
- **Endpoints**: `ws://127.0.0.1:8080/ws/quotes` and `ws://127.0.0.1:8080/api/v1/ws/quotes`
- **Default Behavior**: Newly connected clients have an empty `subscriptions` set, which means they receive **all** normalized quote broadcasts.
- **Client → Server JSON Messages**:
  - Heartbeat: `{"action":"ping"}` → Server replies `{"type":"pong"}`
  - Subscribe to specific symbol: `{"action":"subscribe","symbol":"RELIANCE"}`
  - Unsubscribe from symbol: `{"action":"unsubscribe","symbol":"RELIANCE"}`

### Server → Client Broadcast Frames
1. **Quote Tick Frame (`type: "quote"`)**:
```json
{
  "type": "quote",
  "symbol": "RELIANCE",
  "exchange": "NSE",
  "ltp": 2950.50,
  "prevClose": 2930.00,
  "change": 20.50,
  "percentChange": 0.70,
  "open": 2935.00,
  "high": 2960.00,
  "low": 2925.00,
  "close": 2950.50,
  "bid": 2950.25,
  "ask": 2950.75,
  "volume": 1245000,
  "turnover": 3673372500.00,
  "timestamp": 1764480000,
  "isStale": false
}
```
2. **Session Update Frame (`type: "session"`)**:
```json
{
  "type": "session",
  "state": "OPEN",
  "tradingAllowed": true,
  "istEpoch": 1764480000
}
```
