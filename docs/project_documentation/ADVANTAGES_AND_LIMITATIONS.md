# MarketSim — Advantages, Limitations and Future Scope

## 1. Technical & Functional Advantages (Grounded in Implementation)

1. **Genuine Live Market Data + Risk-Free Local Execution**: `AngelOneSmartAPIProvider` and `AngelOneLiveConnection` stream real NSE/BSE prices while `Broker -> ExecutionService -> MatchingEngine` keeps all order execution 100% local in C++.
2. **Strict Mode Separation & Data Integrity**: `Topbar.tsx`, `Sidebar.tsx`, `api.ts`, and `market_handler.h` explicitly separate `PAPER TRADING` from `LIVE / SIMULATED / DISCONNECTED` and block synthetic ticks, fake OHLC bars, and mock price fallbacks when `data_mode === "LIVE"`.
3. **ACID Persistence & Deterministic Fill-Replay Recovery**: SQLite 3.54.1 (`WAL`, `synchronous=FULL`), integer-paise storage, single-transaction `OrderService::persistExecution()`, and chronological fill replay (`PortfolioService::restorePortfolio()`) guarantee consistent balances across crashes/restarts.
4. **Integrated Quantitative Analytics & Isolated Simulations**: Read-only `PortfolioIntelligence` and cloned-state What-If, Stress Test, Rebalancing, Efficient Frontier, and GBM Monte Carlo endpoints allow quantitative experimentation without mutating real account state.
5. **Modular C++17 Core**: `marketsim_core` has zero HTTP or database dependencies and is shared cleanly across the console app, Qt 6 GUI, HTTP backend, and C++ test suites.

---

## 2. Current Limitations (Honest Assessment)

1. **Web Backtesting REST Endpoint Missing**: `BacktestEngine` is implemented in `backtest/backtestengine.cpp` (and used in `GUI/backtestpage.cpp` and `TESTS/phase4tests.cpp`), but `backend/server_main.cpp` does not register `POST /api/v1/backtest`, so `BacktestingPage.tsx` displays `BacktestUnavailableNotice`.
2. **No Historical OHLC / Time-Series Feed in Backend**: `MarketApi.getOhlc()` returns `[]` in `LIVE` mode (unavailable notice on `StockDetailPage.tsx`), and `GET /api/v1/analytics/correlation` explicitly returns `available: false` because per-symbol historical price series are not persisted.
3. **Efficient Frontier Default Inputs**: When custom returns/covariance are omitted, `computeEfficientFrontier()` uses heuristic asset returns and a fixed $\rho = 0.30$ correlation assumption rather than empirical multi-asset returns.
4. **Watchlist Persistence Is Local-Only**: `WatchlistApi` stores watchlists in browser `sessionStore` (`localStorage`) rather than SQLite.
5. **Single-User Architecture & Windows-Bound Live/Crypto APIs**: `app_user` and `account` enforce `CHECK(id = 1)`. `crypto.cpp` uses Windows BCrypt and `angelone_live_connection.cpp` uses WinHTTP/IPHelper, tying the live/auth backend to Windows.
6. **Annual Holiday Calendar Scope**: `MarketSessionManager::isHolidayCalendarConfigured(year)` covers `2026` (all 16 official NSE weekday holidays including `2026-01-15` per `NSE/CMTR/72260`). Years without an official configured calendar explicitly return `false`.
7. **28-Instrument Live Universe & Market-Hours Verification**: Live subscriptions cover 23 NSE equities + 5 indices (`NIFTY 50`, `NIFTY BANK`, `NIFTY IT`, `NIFTY MIDCAP 100`, `SENSEX`). Real index/equity tick flow can only be observed during NSE trading hours (`09:15–15:30 IST`, Mon–Fri, non-holiday).
8. **Static Synthetic Liquidity Ladder**: Paper fills match against a 5-level synthetic liquidity ladder around the latest price rather than real L2 exchange order-book depth.

---

## 3. Possible Future Improvements
- Register `/api/v1/backtest` in `backend/server_main.cpp` to connect `BacktestingPage.tsx` to `backtest::BacktestEngine`.
- Persist historical OHLC bars in SQLite (or fetch Angel One historical candle API) to unlock `LIVE` candlestick charts, empirical covariance for Efficient Frontier, and live Correlation heatmaps.
- Move `WatchlistApi` storage into a SQLite `watchlists` table.
- Add `2027+` NSE annual holiday tables once published by NSE.
- Abstract OS crypto/HTTP calls (`OpenSSL` EVP/TLS) for Linux/macOS portability.

## 4. Deliberately Excluded from Scope
- Real-money order routing to Angel One or any live broker.
- Multi-tenant cloud user management or public SaaS deployment.
- Derivatives (F&O) Greeks, options chains, or high-frequency co-location execution.
