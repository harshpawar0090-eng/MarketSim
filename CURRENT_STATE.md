# MarketSim — Current State

**Prepared:** 10 November 2026  
**Evidence basis:** Inspection of the supplied `MARKET_SIM(2).zip` archive, its C++ source, CMake file, test source files and archived Git metadata.  
**Important:** This is the state of the supplied archive snapshot. It may differ from the latest local `MARKET_SIM` workspace currently open in Antigravity. Antigravity must check the local workspace before acting.

## 1. Executive summary

The supplied snapshot is not merely the original console assignment. It contains a C++17 core, a Qt 6 Widgets desktop GUI, a broker/execution architecture, an order book and matching engine, risk/margin/short-position support, historical replay, backtesting and portfolio intelligence.

However, the application still starts from in-memory objects, uses a synthetic market generator by default, and exposes a manual market-tick control in the Qt GUI. No application login, SQLite/PostgreSQL database, persistent account/transaction storage, external market-data adapter or C++ HTTP backend was found in the supplied source tree.

## 2. Evidence labels used in this document

- **Present in source:** The relevant source files/classes exist in the archive and support the stated responsibility.
- **Documented claim:** A project note describes it, but the current runtime behaviour has not been independently executed in this preparation.
- **Not found in snapshot:** No corresponding implementation was found in the supplied source tree. Verify the live workspace before treating this as definitive.
- **Not verified:** Tests/build/runtime were not executed in this environment.

## 3. Repository and Git snapshot

The supplied archive includes Git metadata. Its recorded branch/status at inspection was:

- Branch: `main`.
- `main` was shown tracking `origin/main`.
- Recorded HEAD: `27e3665` — `Complete MarketSim Qt platform integration`.
- Recorded commit date: 4 October 2026, 22:29:54 +0530.
- The archived working tree contained **74 modified tracked files** and **one untracked top-level entry, `ProjectContext/`**.

This is a potentially important dirty working tree. It is an observation about the uploaded ZIP, not a claim about the current local Antigravity workspace. Do not run `git reset --hard`, `git clean`, force-checkout, or blanket staging/committing commands. First inspect the actual local `git status`, preserve a backup and inspect changes before creating a baseline commit or branch.

## 4. Source layout observed in the archive

```text
MARKET_SIM/
├── market/                 # Market, instruments, quotes, clock, price engine, index/statistics
├── trading/                # Basic Order / BuyOrder / SellOrder abstractions
├── portfolio/              # Cash, holdings/positions, transactions and P&L
├── execution/              # Orders, OrderBook, MatchingEngine, ExecutionService, fills
├── broker/                 # Broker facade
├── risk/                   # RiskManager, margin and risk checks
├── analytics/              # PortfolioIntelligence and analytics structures
├── historical/             # OHLCV data, CSV load/save, MarketReplay
├── backtest/               # Strategy interface and BacktestEngine
├── simulation/             # BullScenario, BearScenario, CustomScenario
├── app/                    # Market and index seeding
├── UI/                     # Console menu
├── GUI/                    # Qt 6 Widgets pages and AppContext
├── TESTS/                  # Phase 3, Phase 4 and Phase 5 test sources
├── ProjectContext/         # Duplicate/older-looking source tree; untracked in archive Git status
├── main.cpp
├── cmakelists.txt
├── README.md
├── CURRENT_STATE.md
├── PROJECT_CONTEXT.md
└── PHASE_HISTORY.md
```

The root build file in the archive is named `cmakelists.txt` with lowercase initial letter. CMake's conventional filename is `CMakeLists.txt`. Windows is generally case-insensitive, but a case-sensitive environment/CI may not find the lowercase name. Treat this as a small build-portability issue to verify and correct as a separate change.

The build directory and compiled executables are included in the archive. They are generated artifacts, not reliable proof that the present source tree builds. The `.gitignore` already ignores `build/`, but it does not yet include all planned web, database and secret-file patterns.

## 5. Existing implementation found in source

### 5.1 Market

Present in source:

- `Market`, `MarketClock`, `Instrument`, `Quote`, `Stock` and `PriceHistory`.
- `PriceEngine` and `Market::tick()` for generated market movement.
- OHLC history, volume and turnover structures.
- `MarketIndex` and `MarketStatistics`.
- Seeded fictional instruments and a MarketSim 50 basket through `app/marketseed.*`.

The current market generator is synthetic. No Upstox, Angel One, NSE or BSE adapter was found.

### 5.2 Trading and execution

The current-state notes and source tree describe/support:

- Market, limit, stop, stop-loss, take-profit and stop-limit order types.
- Order IDs, lifecycle/status, cancellation and pending triggers.
- Per-symbol order books, bid/ask sides, multiple price levels, price-time priority and FIFO within price levels.
- Best bid/ask and market-depth views.
- Matching, resting-order-price execution, multi-level execution and partial fills.
- Self-trade prevention and a market-maker liquidity/refresh model.
- Fill/trade history.
- `ExecutionService` for validation, reservations, trigger processing, fill settlement, margin enforcement and forced liquidation.
- `Broker` as a facade over the execution path.

The matching engine does not own portfolio accounting. Preserve this separation.

### 5.3 Risk, margin and short positions

The supplied `CURRENT_STATE.md` and source identify:

- Buying-power and order/position quantity controls.
- Maximum gross exposure.
- Configurable short-selling enablement.
- Initial and maintenance margin settings, liquidation buffer and leverage.
- Margin-state evaluation and automatic liquidation support.
- Long and short positions, partial covering and realised/unrealised P&L.

The margin model is explicitly educational/simplified. It must not be described as an exact reproduction of NSE/SEBI margin rules.

### 5.4 Portfolio and analytics

The portfolio source represents cash, holdings/positions, average entry price, long/short quantity, realised P&L, unrealised P&L and transaction records in application memory.

`PortfolioIntelligence` provides structures/calculations for portfolio overview, positions, sector allocation, exposure, concentration, risk warnings, drawdown, performance and snapshots. Some analytics are therefore already present and should be extended, not duplicated.

### 5.5 Historical data and backtesting

Present in source:

- `HistoricalBar`, `HistoricalSeries` and `HistoricalDataSet`.
- CSV load/save for historical series.
- Synthetic historical-series generation.
- `MarketReplay`.
- Strategy interface and sample strategies including Buy-and-Hold and Moving-Average-Crossover.
- `BacktestEngine` using market, broker, risk, execution, matching and portfolio components.
- Backtest metrics including equity curve, trades, benchmark return, transaction costs and drawdown-related fields.
- `BacktestConfig` has starting cash, flat `commissionPerOrder`, `slippageBps`, optional benchmark symbol and risk configuration.

The historical dataset currently documents a simplifying equal-step-count alignment rule across symbols. It is not a general exchange-calendar alignment engine.

### 5.6 What-If simulation

The source contains:

- `BullScenario`: uniform percentage increase for all market stocks.
- `BearScenario`: uniform percentage decrease for all market stocks.
- `CustomScenario`: symbol-specific percentage changes.
- `SimulationEngine::run`: read-only use of the real portfolio/market to calculate baseline and hypothetical values for holdings.

The implementation protects the real market and portfolio from mutation by accepting const references. It is a useful starting point, but it is not yet a full cloned-portfolio trade simulator. The inspected calculation does not model a hypothetical cash ledger, full hypothetical order execution, a complete Indian transaction-cost schedule, or a full pre/post portfolio-risk comparison.

### 5.7 Qt GUI

The root `GUI/mainwindow.cpp` constructs these pages:

- Dashboard.
- Market.
- Stock Detail.
- Trading.
- Portfolio.
- Risk.
- Charts.
- Historical Replay.
- Backtesting.

`AppContext` constructs a seeded market, market index, a new portfolio using `AppConfig::startingCash`, execution service, broker and portfolio intelligence. It records an initial snapshot.

`AppContext::advanceTick()` calls the synthetic `market_.tick()`, updates the index, calls `broker_.onMarketUpdate()`, records a snapshot and emits UI state changes. `MainWindow` has an `Advance Market Tick` button. This confirms the current Qt GUI uses manual synthetic progression; live-feed mode must be designed as a separate update path.

## 6. Persistence and external connectivity

| Capability | State in supplied snapshot |
|---|---|
| Historical-series CSV import/export | Present in source |
| User login/authentication | Not found |
| SQLite/PostgreSQL application database | Not found |
| Persistent user account | Not found |
| Persistent cash/positions across restart | Not found |
| Persistent orders/fills/trade history across restart | Not found |
| External market-data API adapter | Not found |
| WebSocket market-data client | Not found |
| C++ HTTP backend/API server | **Present** — `marketsim_backend` (cpp-httplib, Phase 1 PoC) |
| React/web frontend | Not found |
| Manual Qt synthetic tick control | Present in source |

The application currently creates a new `Portfolio` in `AppContext` construction. The source snapshot does not show application account restoration from durable storage.

## 7. Tests and build configuration

Test source files present in the archive:

- `TESTS/Phase3tests.cpp`
- `TESTS/phase3stoptests.cpp`
- `TESTS/phase4tests.cpp`
- `TESTS/phase5portfoliotests.cpp`
- `TESTS/phase3integrationtests.cpp` (empty in the supplied snapshot)

The test sources use check counters and cover execution, order behaviour, historical/replay/backtesting and portfolio-intelligence behaviour.

The root `cmakelists.txt` defines the `marketsim_core` static library, a console `marketsim` target, a conditional Qt 6 `marketsim_gui` target, and a `marketsim_backend` HTTP server target (Phase 1, `backend/` subdirectory). It does **not** define explicit CTest/test executable targets for the test source files. The prebuilt test executables in the project root are the Phase 1–5 regression test runners.

The existing test suites were verified on branch `feature/marketsim-upgrade` on 11 November 2026:

- `phase3_tests.exe` — 106 checks, 0 failed — PASSED
- `phase3_stop_tests.exe` — 186 checks, 0 failed — PASSED
- `phase4_tests.exe` — 163 checks, 0 failed — PASSED
- `phase5_tests.exe` — 249 checks, 0 failed — PASSED
- **Total: 704 checks, 0 failed**

**No build or test executable was run while preparing this document.** Current compile/test status is therefore **not verified**. The live Antigravity workspace should run the project's actual Windows build and test commands before changes are made.

## 8. Documentation conflicts

The supplied docs are inconsistent with the source tree:

- `README.md` describes an older console-only project with a small fictional-stock MVP.
- `PROJECT_CONTEXT.md` says Phase 3 is current and instructs Claude to build complete files, but the source tree includes more advanced historical, backtest, analytics and Qt GUI modules.
- `PHASE_HISTORY.md` describes an earlier phase progression and is not a complete description of the current source tree.
- `CURRENT_STATE.md` describes Phase 4/5 as future even though the archive contains historical replay, backtesting, portfolio intelligence and a Qt GUI.

This newly prepared file should replace the stale root `CURRENT_STATE.md` only after it is copied into the actual local project and checked against that working tree.

## 9. Immediate missing capabilities for the agreed direction

1. Single-user login and secure local session.
2. SQLite repositories and durable account/portfolio/trade state.
3. A C++ HTTP/WebSocket backend layer.
4. A React + TypeScript web frontend.
5. A provider adapter for authorised market data.
6. Automatic quote-driven updates in live mode.
7. Clear separation of live quotes, synthetic/replay data and simulated fills.
8. Persistent transaction ledger and restart recovery tests.
9. Indian transaction-cost breakdown for simulated trades (the backtest currently has flat commission/slippage inputs, not the complete cost schedule).
10. A What-If scenario UI and more complete hypothetical trade/cash/risk impact calculations.

## 10. Rules for updating this document

- Record only code that exists and has been tested or clearly label it as unverified.
- Update the test section with exact commands, counts and outcomes.
- Record the date and branch/commit used for each state update.
- Do not copy historical test counts forward as if they were rerun.
- Keep planned items in `ROADMAP.md`, not in the implemented-feature list.
