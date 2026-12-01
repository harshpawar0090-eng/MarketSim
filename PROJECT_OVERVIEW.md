# MarketSim — Project Overview

**Document status:** Working project brief  
**Prepared:** 10 November 2026  
**Project language:** C++17 for the existing core and planned backend  
**Initial operating model:** Single-user, local-first paper-trading application

## 1. What MarketSim is

MarketSim is an educational Indian-equity-market portfolio-management and paper-trading application. It is built around an existing C++17 market and trading engine. The system models orders, order matching, fills, portfolio positions, cash, risk and historical strategy testing.

The next development goal is to turn the existing engine into a usable application with:

- A modern browser-based frontend.
- A C++ backend/API layer that reuses the existing C++ engine.
- Local persistent storage so account state and transaction history survive application restarts.
- A single-user login screen.
- An optional authorised market-data connection, initially evaluating Upstox.
- Automatic quote updates when a supported feed is connected.
- Portfolio analytics and an expanded What-If scenario workspace.

The immediate target is **one user: the project owner**. Do not build public registration, multi-tenant account management, an admin console or shared market-data distribution unless the scope is deliberately changed later.

## 2. What the application should do

A user should be able to:

1. Open MarketSim and authenticate through a login screen.
2. Load the same saved paper-trading account after closing and reopening the application.
3. See cash, holdings, positions, orders, fills and complete historical buy/sell activity.
4. Browse supported Indian equity instruments and view the latest available quotes.
5. Place simulated/paper orders through the existing broker, risk and execution architecture.
6. See order states, partial fills, rejections and execution details.
7. Track realised and unrealised P&L, portfolio value, exposure and risk metrics.
8. Run hypothetical market or portfolio scenarios without mutating the real paper account.
9. Replay historical data and backtest strategies using the existing historical/backtesting modules.

## 3. Operating modes

MarketSim should support clearly separated data modes:

### 3.1 Live quote mode

- Connect to one market-data provider account authorised by the project owner.
- Use the provider's permitted feed to update displayed quotes and portfolio valuations.
- Clearly show provider, timestamp and data freshness.
- Treat all MarketSim orders and fills as simulated. No order is sent to NSE/BSE or a broker for real execution.
- Do not redistribute the owner's provider feed to other users.

### 3.2 Historical/replay mode

- Load historical OHLCV data through the existing historical-data representation.
- Advance the replay clock in a controlled manner.
- Use the existing broker, risk and execution path for strategy/backtest execution where appropriate.
- Clearly label replay data and simulated execution.

### 3.3 Synthetic/demo mode

- Use the existing synthetic market generator when no live provider is configured, during offline development, or when the market feed is unavailable.
- Clearly label synthetic prices as simulated data.
- Do not silently fall back from a disconnected live feed to synthetic prices while presenting the result as live.

## 4. Product boundaries

### In scope for the initial release

- One local application user and a login screen.
- C++17 core and C++ backend.
- Browser frontend (React + TypeScript is the current recommended choice).
- SQLite persistence.
- Single authorised market-data connection, subject to provider terms and account eligibility.
- Paper trading only.
- Existing order, fill, position, risk, replay and backtesting functionality.
- Portfolio history, transaction history, cost transparency and core risk analytics.
- A practical What-If scenario sandbox.

### Explicitly out of scope for the initial release

- Real-money order placement.
- Public multi-user hosting or multi-tenant accounts.
- Redistribution of one broker's feed to unrelated users.
- Exchange-grade order-book replication or claims of real NSE/BSE execution.
- Full derivatives/F&O platform.
- SLB-compliant delivery short-selling workflow.
- AI-generated investment advice or guaranteed price predictions.
- A second permanent Qt frontend after the web frontend reaches functional parity.

## 5. Existing project foundation

The supplied project snapshot contains the following substantial C++ modules:

- Market and price engine.
- Trading order types.
- Broker facade.
- Order book and matching engine.
- Execution service and fill generation.
- Risk and margin management, including short positions and forced liquidation.
- Portfolio accounting and transaction records in memory.
- Portfolio intelligence and risk/performance analytics.
- Historical OHLCV datasets and CSV load/save.
- Market replay and strategy backtesting.
- Bull, bear and custom What-If scenario classes.
- Console and Qt 6 desktop interfaces.

See `CURRENT_STATE.md` for evidence-based details and limitations. The supplied archive is a snapshot, not a guarantee of the present Antigravity working tree.

## 6. UI direction

Use the supplied NSE website screenshots as information-architecture references, not as a page-by-page copy. The web application should feel like a modern trading terminal and be more focused on a user's account than an exchange information portal.

Important reference elements to adapt where useful:

- Persistent market/index strip and stock/company search.
- Market statistics: advances, declines, unchanged, 52-week highs/lows and circuit information where available.
- Market turnover and product/segment summaries only where relevant to the supported instruments.
- Market snapshot tabs such as gainers, losers, most active by value and most active by volume.
- Stock detail pages with charts, quotes, volume and order entry.
- Corporate announcements/actions and IPO information only if a suitable authorised data source is later identified.
- Clear top-level navigation, quick links, accessible tables, alerts and a visible data-freshness indicator.

Prioritise readable layouts, useful information density, responsive behaviour, consistent interaction patterns and clear distinction between live, delayed, historical and synthetic data. The frontend may use a professional dark theme, but usability and legibility take priority over visual effects.

## 7. Product principle

MarketSim should be a **reliable paper-trading and portfolio-analysis application**, not a collection of superficial screens. Financial state must be internally consistent, historical transactions must be auditable, stale prices must be identified, and simulated fills must never be represented as real exchange fills.

## 8. Academic positioning and novelty

Do not claim that MarketSim invented portfolio simulation, digital twins, Monte Carlo analysis or portfolio optimisation. Those concepts and tools already exist.

A defensible project contribution is the integration of:

- A persistent C++ paper-trading engine.
- Market-data-aware portfolio valuation.
- Transparent simulated execution and Indian transaction-cost modelling.
- Portfolio-aware What-If trade and market-shock analysis.
- Before/after comparisons of cash, positions, exposure and risk.

Describe the central feature as a **portfolio What-If scenario sandbox** or **portfolio impact analysis module**. “Portfolio Digital Twin” may be used as an informal product label only if its scope is clearly defined and no world-first claim is made.

## 9. Important terms

- **Paper trading:** simulated trading with virtual capital; no real exchange order is placed.
- **Persistent state:** saved account data is restored after the application restarts.
- **Quote/market data:** external price and market information; it is distinct from order execution.
- **Order:** instruction to buy or sell; it is not necessarily executed.
- **Fill/trade:** the simulated execution of some or all of an order.
- **Position:** current exposure resulting from executed fills.
- **Realised P&L:** profit/loss from quantities that have been closed.
- **Unrealised P&L:** marked profit/loss on open positions.
- **Slippage:** difference between an expected reference price and simulated execution price.
- **Liquidity:** the availability of quantity to trade at or near a price.
- **Scenario:** hypothetical change applied to a separate simulation state; it must not mutate the user's actual paper account.

## 10. Source-of-truth rule

The current source files, actual build configuration and executed test results are authoritative. AI conversation history, old README statements and undocumented claims are not proof of implementation. Update `CURRENT_STATE.md` and `AI_HANDOFF.md` after each meaningful milestone.
