# MarketSim Frontend — Stages 1–3

Premium NSE-inspired paper-trading terminal frontend.

- **Stage 1:** design system, app shell/navigation, auth (mock, single-user), main dashboard, typed mock-data/service layer.
- **Stage 2:** Markets (indices, breadth, gainers/losers, sector performance, active stocks, full instrument table), Stock Detail (candlestick + volume chart, key stats, company info, buy/sell entry points), Watchlists (create/rename/delete, search, add/remove symbols).
- **Stage 3:** Trading (market/limit order ticket with validation, preview and confirmation), Portfolio & Holdings (live P&L, allocation, performance chart), Orders & Trade History (status filters, search, cancel with confirmation, CSV export for both orders and fills).

Analytics, Scenario Lab, Backtesting and Settings remain placeholders for later stages.

## Stack
React 18 · TypeScript · Vite · Tailwind CSS · Radix primitives (shadcn-style) · Apache ECharts (portfolio/sector/market charts) · TradingView Lightweight Charts (candlesticks + volume) · React Router.

## Install & run
```bash
npm install
npm run dev
```
Open http://localhost:5173 — sign in with any username and a password of 4+ characters (hint shown on screen: `demo` / `demo1234`).

```bash
npm run build     # production build (tsc -b && vite build)
npm run lint       # eslint
npm run preview    # preview the production build
```

## Project structure
```
src/
  components/
    ui/          shadcn-style primitives (button, card, badge, input, dialog, tabs, toast, label)
    layout/      AppShell, Sidebar, Topbar, ProtectedRoute, nav config
    dashboard/   Dashboard widgets (metric cards, indices strip, breadth, movers, sector pie, portfolio chart, watchlist, transactions)
    markets/     StockTable (sortable/searchable), SectorPerformanceList (Stage 2)
    charts/      CandlestickChart — Lightweight Charts wrapper for OHLC + volume (Stage 2)
    trading/     OrderTicket — buy/sell form with preview + confirm dialog (Stage 3)
    orders/      OrdersTable, TradesTable — filters, search, cancel, CSV export (Stage 3)
  pages/         Route-level screens: Login, Dashboard, Markets, StockDetail, Watchlists,
                 Trade, Portfolio, Orders, Placeholder (Analytics/Scenario Lab/Backtesting/Settings)
  context/       AuthContext, WatchlistContext, TradingContext — shared session state
  services/      api.ts — typed service layer over mock data; swap internals for real
                 fetch()/WebSocket calls to the C++ backend later without touching components
  data/          mockData.ts, instruments.ts — NSE-style mock data generators;
                 store.ts — mutable in-session store simulating Broker/Portfolio state
                 (orders, trades, holdings, cash, watchlists) so Buy/Sell actions are
                 reflected consistently across Dashboard, Portfolio, Orders and Trade
  types/         Shared TypeScript domain types (Quote, Holding, OrderRecord, PortfolioSummary, etc.)
  hooks/         useAsync — consistent loading/error/empty state handling
  lib/           utils.ts (cn, currency/number/percent formatters), csv.ts (CSV export)
```

## Design system
Light theme only. Palette: background `#F7F8FC`, surface `#FFFFFF`, primary `#373080`, secondary `#6257A6`, accent `#F2B632`, positive `#16864B`, negative `#D64545`. Tokens live in `tailwind.config.ts`; shared table/scroll styles in `src/index.css`.

## Shneiderman's Golden Rules in this build
- **Consistency:** one design system, one table style (`.fin-table`), one tab/dialog/toast pattern reused across every page.
- **Universal usability:** keyboard-operable sort headers, labelled inputs, focus rings, `aria-*` attributes on interactive controls.
- **Informative feedback:** loading skeletons, toasts on every create/update/delete/order action, inline validation messages.
- **Dialogs that yield closure:** order placement and watchlist deletion both end in an explicit confirm/cancel dialog, never a silent background action.
- **Error prevention:** order tickets validate quantity, price and available cash/holdings *before* showing the confirmation dialog.
- **Easy reversal:** cancel an open order, remove a watchlist symbol, or rename/delete a watchlist — all reversible actions are one click with a confirmation for destructive ones.
- **Keep users in control:** no auto-submitted orders; every state-changing action requires an explicit click.
- **Reduce short-term memory load:** holdings/orders tables always show symbol + context (sector, order ID) rather than relying on recall.

## API layer (for later backend integration)
`src/services/api.ts` exposes `AuthApi`, `MarketApi`, `PortfolioApi`, `WatchlistApi`, `OrdersApi`. Every method returns a `Promise`. Backend is **C++17 + cpp-httplib + SQLite** (not Drogon) — replace each mock implementation with a `fetch()` call to the real REST endpoints when backend integration begins; a WebSocket transport for live quotes can be added later without changing any component. `OrdersApi.placeOrder` / `cancelOrder` currently simulate the Broker → Risk → ExecutionService → Portfolio pipeline in-memory (`src/data/store.ts`) — this is the seam to replace first.

## Note on this build
This sandbox has no outbound network access, so `npm install` / `npm run build` / `npm run lint` could not be executed here to verify compilation. All files were written by hand against known-correct Vite/React/TS/Tailwind/Radix/lightweight-charts/echarts APIs and manually cross-checked for consistent imports, prop types and route wiring. Please run `npm install && npm run dev` locally as the first step — if anything surfaces, send me the exact error and I'll fix it immediately.


### Demo account persistence and simulated execution

The Stage 1–3 preview stores mock account state (cash, holdings, orders, fills, watchlists and portfolio snapshots) in this browser's `localStorage`. Open LIMIT orders reserve buying power or sellable shares and are checked automatically against the synthetic quote feed. Sell fills update realised P&L. This is only a local demonstration adapter; it is not the production C++/SQLite backend and does not connect to NSE/BSE or place real orders. See `INTEGRATION_NOTES.md` for the exact preview rules.
