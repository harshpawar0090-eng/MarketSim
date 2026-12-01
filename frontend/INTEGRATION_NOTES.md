# MarketSim Frontend — Stages 1–3 Integration Package

This folder is the React frontend extracted from Claude's delivery and prepared for placement at `MARKET_SIM/frontend/`.

## Scope delivered
- **Stage 1:** Login (mock auth), app shell/navigation, Dashboard, design system, typed mock-data/service layer.
- **Stage 2:** Markets overview, Stock Detail (candlestick + volume), Watchlists (full CRUD).
- **Stage 3:** Trading (buy/sell ticket), Portfolio & Holdings, Orders & Trade History (cancel, CSV export).
- Analytics, Scenario Lab, Backtesting, Settings remain placeholders (`PlaceholderPage`) for later stages.

## Important integration status
- The frontend is NOT yet connected to the C++ backend.
- `src/services/api.ts` intentionally returns mock data, backed by a mutable in-memory
  session store (`src/data/store.ts`) so Buy/Sell/Cancel/Watchlist actions are reflected
  consistently across screens for the rest of the session.
- Backend uses `cpp-httplib` + SQLite (not Drogon).
- `OrdersApi.placeOrder` simulates the Broker → Risk → ExecutionService → Portfolio pipeline:
  MARKET orders fill immediately at LTP, LIMIT orders rest as OPEN. This is the first seam to
  replace with real HTTP/WebSocket calls.
- The Topbar labels the quote mode as `Simulated Data`; no live exchange status is claimed.
- No backend API credentials or secrets belong in this frontend.

## Run
```powershell
npm install
npm run build
npm run lint
npm run dev
```

Open the Vite URL, normally `http://localhost:5173`.

`node_modules/` and `dist/` are intentionally not included.


## Stage 1–3 mock trading behaviour (preview only)

- Demo account, orders, fills, watchlists, cash, positions, realised P&L and portfolio snapshots are persisted in browser `localStorage` under `marketsim.mock-trading.v2`. This is browser-local demo persistence, not the production SQLite account store.
- Buy limit orders reserve estimated cash (limit price × remaining quantity plus the current 0.15% demo charge estimate). Sell limit orders reserve the corresponding unfilled share quantity. Cancelling or filling an order releases its remaining reservation because reservations are derived from active orders.
- The synthetic quote feed advances periodically in the browser. Resting LIMIT orders execute automatically when the simulated price becomes marketable (BUY when LTP is at/below limit; SELL when LTP is at/above limit). Execution is full-quantity in this preview; partial-fill simulation remains a future enhancement.
- Sell fills update realised P&L using average-cost accounting and deduct the demo exit charge. Portfolio history stores the seeded demo curve plus updated current-day mark-to-market snapshots after simulated price ticks and fills. Historical points before the demo session remain synthetic.
- The mock service layer is deliberately isolated so it can later be replaced by C++ REST/WebSocket calls. Do not treat browser localStorage or the synthetic matching logic as real brokerage/exchange execution.
