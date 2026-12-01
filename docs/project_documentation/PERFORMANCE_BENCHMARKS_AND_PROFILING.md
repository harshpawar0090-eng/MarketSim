# MarketSim — Performance Benchmarks & Profiling Guide

This document records **directly measured** test and benchmark results from the MarketSim repository alongside **derived algorithmic complexity estimates** and **unmeasured profiling recommendations**. No performance numbers are fabricated.

---

## 1. Directly Measured Results (Observed in Test Runs)

### 1.1 Hardening Suite Benchmarks (`TESTS/hardening_tests.cpp`)
Executed via `.\build\backend\hardening_tests.exe` on the Windows development environment:

| Benchmark | Measured Result | Source |
|---|---|---|
| **SQLite 100 Single-Row Commits (`PRAGMA synchronous = NORMAL`)** | `1.4277 ms` total (`0.014277 ms/commit` avg) | `TESTS/hardening_tests.cpp` (T16) |
| **SQLite 100 Single-Row Commits (`PRAGMA synchronous = FULL`)** | `31.9067 ms` total (`0.319067 ms/commit` avg) | `TESTS/hardening_tests.cpp` (T16) |
| **PBKDF2-HMAC-SHA256 (`600,000` iterations, `BCryptDeriveKeyPBKDF2`)** | `99.8838 ms` per hash/verify | `TESTS/hardening_tests.cpp` (BENCH) |

**Engineering Trade-off Observed**:
- `synchronous = FULL` is ~22.3x slower per commit than `NORMAL` (`0.319 ms` vs `0.014 ms`), which is deliberately chosen in `backend/db/database.cpp` for financial durability on order/ledger commits while still completing in sub-millisecond average time per transaction.
- `600,000`-iteration PBKDF2 takes ~`99.88 ms` per login/setup — fast enough for interactive login, expensive enough to deter brute-force attacks.

### 1.2 Automated Verification Suite Totals
| Test Executable | Result |
|---|---|
| `market_data_tests.exe` | 211 passed, 0 failed |
| `analytics_tests.exe` | 69 passed, 0 failed |
| `hardening_tests.exe` | 96 passed, 0 failed |
| `phase2b_tests.exe` | 73 passed, 0 failed |
| `acceptance_gap_tests.exe` | 32 passed, 0 failed |
| `db_smoke_tests.exe` | 34 passed, 0 failed |
| `http_api_tests.exe` | 70 passed, 0 failed |
| **Total C++ Checks** | **585 passed, 0 failed** |
| **Frontend (`eslint .`, `tsc -b && vite build`)** | **0 errors (2,607 modules bundled)** |

---

## 2. Database & Concurrency Configuration (`backend/db/database.cpp`)

| Parameter | Configuration | Performance & Concurrency Impact |
|---|---|---|
| **Journal Mode** | `PRAGMA journal_mode = WAL` | Allows concurrent readers alongside single-writer transactions without blocking read queries. |
| **Synchronous** | `PRAGMA synchronous = FULL` | Forces OS fsync on every commit; prioritizes durability over raw write throughput. |
| **Thread Safety** | `SQLITE_OPEN_FULLMUTEX` + `AppState::mtx_` | Serializes HTTP handler state access at `AppState` while protecting SQLite handles. |
| **Primary Indexes** | Indexed on `account_id`, `status`, `idempotency_key`, `(exchange, exchange_token)`, `token_hash` | Avoids full table scans on order history, ledger pagination, and token lookup. |

---

## 3. Derived Algorithmic Complexity Estimates

*(Analytical complexity derived from reading the C++ source; runtime latency for these workloads has not been benchmarked separately.)*

| Component | Operation | Time Complexity | Notes |
|---|---|---|---|
| **Order Matching (`OrderBook` / `MatchingEngine`)** | Limit/Market match | $O(L \log P + F)$ | Price-time priority matching across $L$ price levels and $F$ fills. |
| **Quote Pipeline (`QuotePipeline::ingest`)** | Tick validation & routing | $O(1)$ average | Hash/map lookup by symbol/token + atomic counter increments. |
| **WebSocket Broadcast (`WebSocketBroadcaster::broadcastQuote`)** | Fan-out to clients | $O(C \log S)$ | Iterates $C$ connected clients; checks `std::set` subscription filter of size $S$ (or $O(1)$ if empty). |
| **Portfolio Valuation (`PortfolioAnalyzer`)** | Summary & holdings report | $O(P)$ | Linear scan over $P$ open positions in `Portfolio`. |
| **Monte Carlo (`analytics_handler.h`)** | GBM simulation | $O(N_{\text{sim}} \times H)$ | Bounded by validation to $N_{\text{sim}} \in [50, 10000]$ and $H \in [5, 2520]$ days. |
| **Efficient Frontier (`analytics_handler.h`)** | Portfolio optimization grid/sampling | $O(K \times M^2)$ | Evaluates $K$ frontier portfolios over $M$ assets. |

---

## 4. Identified Bottlenecks & Unmeasured Profiling Recommendations

1. **Coarse-Grained `AppState::mtx_`**:
   - *Observation*: REST handlers lock `app.getMutex()` for the duration of requests, including `POST /api/v1/analytics/montecarlo` and `POST /api/v1/orders`.
   - *Impact*: Long-running analytics computations can block concurrent market-status or portfolio reads.
   - *Recommendation*: Snapshot `Portfolio` and `Market` under `mtx_`, then release `mtx_` before running Monte Carlo or Efficient Frontier loops.
2. **WebSocket Send Under Network Backpressure**:
   - *Observation*: `WebSocketBroadcaster::broadcastQuote` copies client pointers under `mtx_` and calls `ws->send(payload)` sequentially.
   - *Recommendation*: Benchmark fan-out latency with 50+ concurrent WebSocket clients; consider per-client send queues if slow clients stall the broadcaster thread.
3. **Recommended Profiling Tools (Windows / MinGW)**:
   - **CPU Sampling**: Windows Performance Recorder (WPR) / Windows Performance Analyzer (WPA) or `gprof` (`-pg`) on `marketsim_backend.exe`.
   - **Targeted Microbenchmarks**: Add `std::chrono::steady_clock` timing harnesses for `MatchingEngine` throughput (orders/sec) and `MonteCarlo` (10,000 sims × 2,520 steps) in `TESTS/`.
