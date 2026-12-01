# MarketSim Frontend Stages 1–3 — Fixes Applied

This package keeps the existing Stage 1–3 React/Vite implementation and corrects the mock trading/account behaviours below.

## Implemented

1. **Buy limit-order cash reservation** — open BUY LIMIT orders reserve `remaining quantity × limit price × 1.0015`. The 0.15% charge is a demo estimate. Available cash is total cash minus active buy-limit reservations.
2. **Sell-order quantity reservation** — active SELL orders reserve their unfilled share quantity. The ticket displays held, reserved and available quantities; the service validates again at submission, preventing overlapping sell orders from overselling the same shares.
3. **Realised P&L** — SELL fills now add realised P&L using average cost and subtract exit charges. BUY charges are included in the holding's average cost basis so round-trip realised P&L reflects both sides of the demo charge estimate.
4. **Automatic limit execution** — a clearly labelled synthetic quote feed advances every four seconds. Resting BUY LIMIT orders fill when simulated LTP is at/below the limit; SELL LIMIT orders fill when LTP is at/above the limit. The mock executes the remaining quantity in one fill; partial-fill simulation is not added here.
5. **Browser-refresh persistence** — demo cash, holdings, orders, trades, watchlists and portfolio snapshots are stored in browser `localStorage` under `marketsim.mock-trading.v2`. This is only local preview persistence; the future C++/SQLite backend remains the production source of truth.
6. **Portfolio history updates** — fills and synthetic mark-to-market ticks update and persist the current-day portfolio snapshot. The earlier seeded demo history remains synthetic; new current-day values reflect the simulated account state.
7. **Trading-context error handling** — refresh uses `Promise.allSettled`, preserves successful sections when another request fails, exposes an error message and always clears the initial loading state. The shared async hook also keeps previously loaded data visible while refreshing.

## Verification performed in the preparation environment

- 10 targeted runtime checks passed for buy reservations, sell reservations, overlapping-sell rejection, reservation release, limit execution after a quote crosses the limit, realised P&L, buy-side charge cost basis, portfolio snapshots, watchlist persistence and reload restoration.
- All TypeScript/TSX source files passed a TypeScript transpilation/syntax pass.
- The mock data/store/service layer passed a strict TypeScript check.
- A full `npm run build` / `npm run lint` could not be run in the preparation environment because `npm install` timed out before dependencies were installed. Run those checks on the Windows machine after extracting this package.

## Important limitations

- All prices and executions in Stages 1–3 remain synthetic browser-side demonstrations. No real exchange or broker orders are sent.
- `localStorage` is browser- and origin-specific. It is not a substitute for the MarketSim C++/SQLite backend and does not sync across devices.
- The 0.15% mock charge estimate is illustrative, not an NSE/BSE statutory fee schedule.
- Resting LIMIT orders execute fully when marketable; partial-fill simulation and stop-order matching are separate future work.
- The portfolio chart's earlier seeded history is still demo-generated. Current-day marks and new trades update the persisted snapshot.
