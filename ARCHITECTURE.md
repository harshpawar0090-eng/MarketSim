# MarketSim — Architecture

**Status:** Target architecture and current-code map  
**Prepared:** 10 November 2026

This document distinguishes the **existing architecture** from the **planned architecture**. Planned components must not be described as implemented until code and tests prove that they exist.

## 1. Architecture goals

1. Preserve the existing C++17 trading and portfolio business logic.
2. Add a C++ application-server layer rather than reimplementing the trading engine in JavaScript.
3. Replace the Qt presentation layer gradually with a browser frontend; do not maintain two permanent UIs.
4. Add local persistent storage for the initial single-user application.
5. Keep market-data acquisition separate from simulated order execution.
6. Keep the synthetic market and historical replay modes available for offline use and tests.
7. Make changes incrementally and preserve existing public interfaces wherever practical.

## 2. Existing code modules

The paths below reflect the supplied project archive. The repository contains a mix of upper- and lower-case directory names; Windows may treat these as equivalent, but case-sensitive environments may not. Do not rename directories as part of unrelated work.

| Module/path | Existing responsibility |
|---|---|
| `market/` | `Market`, `MarketClock`, `Instrument`, `Quote`, `Stock`, OHLC history, `PriceEngine`, market index and statistics |
| `trading/` | Earlier/basic `Order`, `BuyOrder`, `SellOrder` abstractions and trading errors |
| `execution/` | Executable order model, order status/types, `OrderBook`, `MatchingEngine`, `ExecutionService`, fills and execution events |
| `broker/` | Application-facing `Broker` facade for orders, market depth and risk/buying-power access |
| `risk/` | `RiskManager`, order checks, account risk, margin status/configuration and forced-liquidation support through execution integration |
| `portfolio/` | Cash, holdings/positions, transaction records, average entry price and realised/unrealised P&L |
| `analytics/` | `PortfolioIntelligence`, portfolio overview, position analytics, sector allocation, exposure, concentration, warnings, drawdown and performance snapshots |
| `historical/` | `HistoricalBar`, `HistoricalSeries`, `HistoricalDataSet`, CSV import/export and synthetic historical-series generation |
| `backtest/` | Strategy interface, sample strategies and `BacktestEngine` using the existing broker/execution/portfolio path |
| `simulation/` | `BullScenario`, `BearScenario`, `CustomScenario`, `SimulationResult` and `SimulationEngine` |
| `app/` | Seed market and index construction (`MarketSeed`) |
| `UI/` | Console menu |
| `GUI/` | Qt 6 Widgets interface and `AppContext` |

## 3. Existing trading flow

The current documented and implemented separation is:

```text
UI / Application caller
        |
        v
     Broker
        |
        v
   RiskManager
        |
        v
 ExecutionService
        |
        v
  MatchingEngine
        |
        v
    OrderBook
        |
        v
   Fill records
        |
        v
Portfolio / Positions
```

Responsibilities must remain separated:

- The broker is the application-facing trading facade.
- `RiskManager` validates orders and evaluates account risk.
- `ExecutionService` coordinates order lifecycle, reservations, triggers, fills and settlement.
- `MatchingEngine` performs matching and generates fills.
- `OrderBook` stores resting orders and maintains price/time priority.
- `Portfolio` consumes fills and owns cash/position accounting.
- The matching engine must not become a second portfolio-accounting implementation.

## 4. Existing market-data flow

The existing synthetic market is seeded by `app/marketseed.*`. `PriceEngine` and `Market::tick()` advance generated prices and market statistics. The market index is updated from the market state.

The current Qt `AppContext` constructor creates a freshly seeded market and constructs a new portfolio using configured starting cash. Its `advanceTick()` method advances the synthetic market, updates the index, calls the broker's market-update path, records a portfolio snapshot and emits GUI state updates.

The Qt `MainWindow` exposes an `Advance Market Tick` button. This is appropriate for controlled synthetic simulation, replay and tests, but must not be the normal live-data update mechanism.

## 5. Existing historical and backtest flow

```text
HistoricalDataSet
       |
       v
   MarketReplay
       |
       v
     Market
       |
       v
    Strategy
       |
       v
     Broker
       |
       v
 RiskManager / ExecutionService
       |
       v
 MatchingEngine / OrderBook
       |
       v
     Fills
       |
       v
   Portfolio
       |
       v
 BacktestResult
```

The historical layer uses timestamped OHLCV bars. The `HistoricalDataSet` implementation documents a simplifying alignment rule: every symbol in a dataset has the same number of bars and replay advances all series by index. Historical series can be loaded from and saved to CSV. Synthetic series generation is also available for tests/demos.

The existing backtest configuration includes starting cash, a flat commission per order intent that generates fills, slippage in basis points for market-order intents, an optional benchmark symbol and risk configuration. This is not yet proof of a complete Indian statutory transaction-charge schedule.

## 6. Existing What-If flow and current limitation

The existing `simulation/` module provides:

- `BullScenario`: applies a uniform percentage increase to all market stocks.
- `BearScenario`: applies a uniform percentage decrease to all market stocks.
- `CustomScenario`: applies percentage changes to selected symbols; unlisted symbols remain unchanged.
- `SimulationEngine::run`: receives const references to the real portfolio and market, calculates baseline and hypothetical market values for current long holdings, and returns per-holding comparison lines.

The simulator is intentionally read-only with respect to the real market and portfolio. In the inspected implementation, its result is primarily a holdings-value shock comparison. It does not yet clone and execute a hypothetical portfolio, model a hypothetical cash ledger, fully account for a new order lifecycle, or return a full pre/post risk and cost breakdown. Do not overstate its current scope.

## 7. Target application architecture

```text
Browser
React + TypeScript + Vite
        |
        | REST (commands/queries) + WebSocket (updates)
        v
C++ application server (Drogon candidate)
        |
        +---- Authentication/session service (one local user initially)
        |
        +---- Market service
        |        |
        |        +---- Market-data provider adapter (Upstox candidate)
        |        +---- Synthetic/replay adapters
        |
        +---- Trading service
        |        |
        |        +---- Existing Broker
        |                 |
        |                 +---- Existing RiskManager
        |                 +---- Existing ExecutionService
        |                           +---- MatchingEngine
        |                           +---- OrderBook
        |                           +---- Portfolio settlement
        |
        +---- Portfolio/query service
        +---- Analytics service
        +---- Scenario service
        +---- Persistence/repository layer
                  |
                  v
              SQLite
```

### Backend framework decision

Drogon is the current preferred C++ HTTP/WebSocket framework candidate. Before a broad migration, make a small Windows proof-of-concept that builds with the project's actual compiler and CMake toolchain, serves a health endpoint, and links the existing `marketsim_core` library. If that spike is disproportionately difficult, stop and reassess before committing to it.

### Frontend decision

React + TypeScript + Vite is the recommended web frontend. It is a presentation/client layer, not the owner of financial calculations or account state. Use REST for commands and queries and WebSocket for streaming updates. The frontend must not contain broker API secrets or authoritative portfolio calculations.

### Database decision

SQLite is the initial database because the first release is single-user and local-first. PostgreSQL is deferred until there is a real requirement for concurrent remote users or a hosted service. Do not introduce PostgreSQL infrastructure merely for appearance.

## 8. Persistence model

Proposed SQLite entities/tables:

| Table | Responsibility |
|---|---|
| `app_user` | One local login identity and password hash |
| `account` | Starting capital, currency, created-at and account configuration |
| `cash_ledger` | Append-only cash movements: initial capital, trade settlement, charges and explicit adjustments |
| `orders` | Order identity, instrument, side, type, quantity, price/trigger, status and timestamps |
| `fills` | Immutable simulated execution records, including price, quantity and timestamp |
| `positions` | Current position projection (rebuildable/reconcilable from fills and ledger) |
| `portfolio_snapshots` | Timestamped equity, cash, exposure and P&L for historical charts |
| `watchlists` | Saved instruments and list ordering |
| `saved_scenarios` | Scenario parameters and result metadata |
| `app_settings` | UI and application preferences |

The executed fills and cash ledger should be the durable financial history. A current `positions` table is a convenient projection, not the only source of truth. The implementation must define transaction boundaries so an order/fill, cash movement and position update cannot be left inconsistent if the process exits or a database operation fails.

Use database transactions for related writes. Add a reconciliation test that rebuilds or verifies positions and cash from the durable records. Do not persist floating-point monetary values without an explicit precision/rounding policy; consider integer minor currency units or a decimal-safe representation.

## 9. Market data must remain separate from paper execution

The market-data adapter receives authorised external quotes and normalises them into MarketSim's internal instrument/quote model. It may update mark prices, charts, market summaries and portfolio valuation.

The existing order book and matching engine remain the paper-execution mechanism. A quote from Upstox is not an exchange execution and does not mean MarketSim has the exchange's full order queue. Simulated fills must be labelled as simulated. The execution model may use permitted quote/depth information as reference inputs, but its fill model must be documented and must not claim exchange-confirmed fills.

Use a provider-neutral interface such as:

```cpp
class IMarketDataProvider {
public:
    virtual ~IMarketDataProvider() = default;
    virtual bool connect() = 0;
    virtual void disconnect() = 0;
    virtual void subscribe(const std::vector<std::string>& instruments) = 0;
    virtual void unsubscribe(const std::vector<std::string>& instruments) = 0;
    // Quote/candle delivery should use callbacks or an event queue defined by the implementation.
};
```

This is an architectural sketch, not an instruction to create that exact interface without first checking the current `Market`/`Quote` APIs.

The live update path should:

1. Receive and decode a provider message.
2. Validate instrument mapping, timestamp, sequence/duplicate conditions and price fields.
3. Update the canonical market quote through an explicit market API.
4. Process relevant stop/trigger logic through the existing broker/execution path only when the update semantics justify it.
5. Revalue the portfolio and record snapshots at a controlled cadence.
6. Publish quote/account updates to the browser through WebSocket.
7. Show feed health and the timestamp of the last valid update.

In live mode, do not also advance the synthetic `PriceEngine` randomly. Keep manual tick/replay controls available only in clearly labelled simulation or replay modes.

## 10. Proposed API surface

Initial REST routes should be small and versioned. Exact route naming is subject to implementation review.

- `GET /api/v1/health`
- `POST /api/v1/auth/login`
- `POST /api/v1/auth/logout`
- `GET /api/v1/session`
- `GET /api/v1/dashboard`
- `GET /api/v1/market/instruments`
- `GET /api/v1/market/quotes`
- `GET /api/v1/portfolio/overview`
- `GET /api/v1/portfolio/positions`
- `GET /api/v1/orders`
- `GET /api/v1/trades`
- `POST /api/v1/orders`
- `DELETE /api/v1/orders/{id}`
- `GET /api/v1/analytics`
- `POST /api/v1/scenarios`

A WebSocket endpoint can publish typed events for quote updates, order-state changes, fills, portfolio changes and feed-health changes. Avoid sending the full portfolio repeatedly on every quote tick if smaller events suffice.

## 11. Single-user authentication and security

- One local account is sufficient initially; no public registration flow is needed.
- Store a password hash using a suitable password-hashing function; never store plaintext passwords.
- Keep broker API secrets out of frontend code, Git and logs.
- Prefer OS-protected credential storage or a well-considered encrypted local secret store for provider credentials.
- Use a secure session cookie/token design appropriate to the local deployment.
- Bind the local server to loopback by default; do not expose it to the public internet without TLS, hardened authentication and a separate security review.
- Validate every request even though there is one user.

## 12. Frontend migration

The current Qt GUI is a reference and transitional interface. Build web functionality incrementally against the C++ API. Keep Qt buildable during the transition if practical, but do not add features to both frontends. Retire/freeze the Qt UI only after the web client covers the required workflows.

Recommended primary pages:

1. Login.
2. Dashboard.
3. Markets / market watch.
4. Stock detail.
5. Trading ticket.
6. Portfolio / holdings.
7. Orders and trade history.
8. Risk and analytics.
9. Historical replay / backtesting.
10. What-If scenario lab.
11. Settings / data connection status.

## 13. Architecture constraints

- C++17 core remains authoritative for matching, risk and portfolio rules.
- Do not duplicate financial business logic in React.
- Do not create a second matching or accounting engine.
- Preserve the broker → risk → execution → matching → fills → portfolio flow.
- External data is not equivalent to exchange execution.
- No manual tick is required in live-feed mode.
- No synthetic random movement should be presented as live data.
- Single user initially; no public multi-user claim.
- No real-money trading in the initial project.
- Add new modules only when there is a concrete feature requiring them.
