# MarketSim — Testing and Verification

## 1. Testing Architecture

MarketSim separates verification into:
1. **Deterministic C++ Unit & Integration Suites**: Run offline in seconds with no network or broker credentials required, using isolated in-memory or temporary SQLite databases.
2. **Live Localhost HTTP API & Restart Suite (`http_api_tests.exe`)**: Spawns two sequential `httplib::Server` instances against the same temporary SQLite file to verify REST endpoints, auth enforcement, order execution, portfolio math, and restart persistence.
3. **Frontend Static & Build Verification**: TypeScript compiler (`tsc -b`), ESLint (`eslint .`), and Vite production bundle (`vite build`).
4. **Live-Market Verification (Broker Hours Only)**: Requires valid `.env` Angel One credentials during NSE market hours (`09:15–15:30 IST`, Mon–Fri, non-holiday). Deterministic tests never substitute for live broker connectivity.

---

## 2. Backend Test Suites & Latest Verified Results

All 7 backend CMake test suites in `build/backend/` were compiled and executed after the latest edits:

| Executable | Source File | What It Validates | Verified Result |
|---|---|---|---|
| `market_data_tests.exe` | `TESTS/market_data_tests.cpp` | `NormalizedQuote` validation, `QuotePipeline` drift/staleness, 51B LTP & 123B Quote binary packet parsing, `MarketSessionManager` IST windows & all 16 official 2026 NSE holidays + unconfigured year behavior, `NseInstrumentService` token mapping (stocks + 5 indices), `WebSocketBroadcaster` framing, `LIVE` mode blocking synthetic ticks | **211 passed, 0 failed** |
| `analytics_tests.exe` | `TESTS/analytics_tests.cpp` | `PortfolioIntelligence` overview/allocation/drawdown, Sharpe/Sortino/VaR/CVaR calculations, Efficient Frontier (2-asset & N-asset), Monte Carlo GBM, strict read-only isolation | **69 passed, 0 failed** |
| `hardening_tests.exe` | `TESTS/hardening_tests.cpp` | Atomic rollback on persistence failure, PBKDF2-SHA256 600k iterations, legacy 100k hash migration, unique salts, SHA-256 hashed session tokens, `PRAGMA synchronous=FULL` & `WAL`, `v2->v3` schema migration | **96 passed, 0 failed** |
| `phase2b_tests.exe` | `TESTS/phase2b_tests.cpp` | Schema migrations, crypto utilities, `AuthService`, `AccountService`, `cash_ledger`, order/fill/position persistence, order cancellation, full restart restoration | **73 passed, 0 failed** |
| `acceptance_gap_tests.exe` | `TESTS/acceptance_gap_tests.cpp` | Pending `STOP` order & resting `LIMIT` order restoration across restart, cash reservation release on cancel, failure injection rollback & in-memory reconciliation | **32 passed, 0 failed** |
| `db_smoke_tests.exe` | `TESTS/db_smoke_tests.cpp` | Stable DB path resolution, SQLite `3.54.1` check, auto-directory creation, FK enforcement, RAII transaction commit/rollback | **34 passed, 0 failed** |
| `http_api_tests.exe` | `TESTS/http_api_tests.cpp` | Health, setup/login/me, idempotent orders, portfolio summary/holdings/history/ledger, analytics allocation, `401` auth guards, `live-status`, indices (`MARKETSIM50`), exact TCS valuation (`10 * ₹2458.83 = ₹24,588.30`, LTP `₹2455.40` -> `₹24,554.00`, `-₹34.30`), and server restart recovery | **70 passed, 0 failed** |
| **Total (7 CMake Suites)** | — | — | **585 passed, 0 failed** |

*(Additional standalone test sources exist in `TESTS/` from earlier core development phases: `Phase3tests.cpp`, `phase3integrationtests.cpp`, `phase3stoptests.cpp`, `phase4tests.cpp`, `phase5portfoliotests.cpp`, and `angelone_auth_test.cpp`.)*

---

## 3. Frontend Verification Results

Verified after the final Phase 3 frontend edits:
- `npm --prefix frontend run lint` (`eslint .`): **0 errors**
- `npm --prefix frontend run build` (`tsc -b && vite build`): **0 errors**, `2607` modules transformed into `dist/index.html`, `dist/assets/index-DqXVyDR9.css`, `dist/assets/index-C-xmYcnG.js`.

---

## 4. Deterministic vs. Live-Market Verification Boundaries

| Verified Deterministically | Requires Live Market Hours (`09:15–15:30 IST`, Mon–Fri) |
|---|---|
| SmartAPI binary packet parsing (51B LTP, 123B Quote), TOTP generation, token mapping | Live SmartStream WebSocket tick delivery from Angel One exchange servers |
| `MarketSessionManager` IST windows & 2026 NSE holidays | Observing live index ticks (`NIFTY 50`, `NIFTY BANK`, `NIFTY IT`, `NIFTY MIDCAP 100`, `SENSEX`) updating in real time |
| Paper order matching, cash reservation, SQLite ACID persistence, restart recovery | End-to-end live-price mark-to-market movement in React UI during continuous trading |
| Portfolio valuation (`TCS` example), VaR/CVaR, Sharpe/Sortino, Efficient Frontier, Monte Carlo | — |
