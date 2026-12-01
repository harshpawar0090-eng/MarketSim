# MarketSim — Project Introduction

## 1. Short Introduction (100–150 Words)

MarketSim is a full-stack Indian equity paper-trading simulator and quantitative portfolio analytics terminal built on a C++17 matching engine, SQLite persistence layer, and React/TypeScript web interface. Unlike basic simulators that rely solely on static or randomly generated prices, MarketSim integrates directly with the Angel One SmartAPI (REST authentication with RFC-6238 TOTP and SmartStream binary WebSocket 2.0) to stream live NSE/BSE equity and index prices while executing all orders strictly inside a local C++ price-time priority matching engine. Users can place paper MARKET, LIMIT, and STOP orders, track persistent INR cash ledgers and holdings, analyze risk metrics (VaR, CVaR, Sharpe, Sortino, drawdown, HHI concentration), optimize portfolios via Markowitz Efficient Frontier, and run isolated What-If, stress-test, rebalancing, and Geometric Brownian Motion Monte Carlo simulations.

---

## 2. Detailed Introduction

### What Is MarketSim?
MarketSim is a local-first, single-user financial simulation platform designed for learning, testing, and analyzing Indian stock market trading and portfolio management. It combines:
1. **A C++17 Quantitative & Execution Core (`marketsim_core`)**: A self-contained domain engine implementing market state, order books, price-time priority matching, pre-trade risk management, portfolio accounting, historical replay, backtesting, and analytics.
2. **A Persistent C++17 Backend Server (`marketsim_backend`)**: An HTTP/REST and WebSocket server powered by `cpp-httplib`, `SQLite 3.54.1` (WAL mode + `synchronous=FULL`), PBKDF2-SHA256 authentication, atomic transaction persistence, and an Angel One SmartAPI live-feed adapter.
3. **A Modern React 18 / TypeScript Frontend (`marketsim-frontend`)**: A responsive web terminal featuring live WebSocket quote updates, multi-screen market discovery, order entry, portfolio tracking, quantitative risk visualizations, and a Scenario Lab.

*(Note: The repository also contains the legacy Console UI (`main.cpp`, `UI/`) and Qt 6 Desktop GUI (`GUI/`) built atop `marketsim_core`.)*

### What Problem Does It Solve?
Aspiring traders, finance students, and quantitative developers face a common gap:
- **Basic paper-trading apps** often use fabricated random-walk prices that do not reflect real market microstructure, or they hide order matching, cash reservation, and P&L accounting behind opaque cloud APIs.
- **Live brokerage terminals** expose real capital to risk and lack built-in quantitative risk decomposition (VaR, CVaR, HHI concentration), Markowitz Efficient Frontier optimization, or isolated What-If / Monte Carlo stress testing.

MarketSim solves this by **separating market data from order execution**: genuine live prices from Angel One SmartAPI (or deterministic synthetic ticks when offline/unconfigured) drive a transparent, persistent local C++ matching engine and quantitative analytics suite—with zero real-money brokerage orders ever transmitted.

### Primary Purpose & Target Audience
- **Finance & Computer Science Students**: Study realistic order-book mechanics, double-entry-style cash ledgers, average-cost accounting, and quantitative risk formulas in readable C++17 and TypeScript.
- **Retail Learners & Strategy Testers**: Practice NSE equity paper trading with genuine live market prices and analyze portfolio concentration and drawdown risk without risking capital.
- **Academic Evaluation / Capstone Teams**: Demonstrate full-stack systems engineering combining C++17 low-level binary parsing, cryptography, relational persistence, REST/WebSocket APIs, and modern React data visualization.

### Scope of the Project
- **In Scope**: Single-user local account setup and authentication; virtual INR capital management; NSE/BSE live quote streaming via Angel One SmartAPI (23 equities + 5 indices) and fallback synthetic mode; local paper execution (MARKET, LIMIT, STOP, STOP_LIMIT); SQLite persistence and restart recovery; portfolio analytics, risk metrics, Efficient Frontier, What-If, stress testing, rebalancing, and Monte Carlo simulation; C++ BacktestEngine core.
- **Out of Scope**: Real-money order routing to any exchange or broker; multi-tenant/multi-user cloud hosting; live options/derivatives Greeks; paid historical tick data vendor feeds.

### What Differentiates MarketSim from a Basic Stock Market Simulator?
| Dimension | Basic Simulator | MarketSim |
|---|---|---|
| **Price Feed** | Hardcoded or random numbers only | Live Angel One SmartAPI binary WebSocket 2.0 (NSE/BSE) + explicit `SYNTHETIC` fallback |
| **Order Matching** | Instant fake fill at current LTP | C++ `MatchingEngine` with `OrderBook` (5-level liquidity ladder, price-time priority, partial fills, cash/share reservation) |
| **Persistence** | Browser `localStorage` or in-memory | Atomic SQLite transactions (`WAL`, `FULL` sync), paise integer accounting, fill-replay recovery on restart |
| **Risk & Analytics** | Simple total P&L only | Sharpe, Sortino, VaR/CVaR (95%/99%), Max Drawdown, HHI concentration, Markowitz Efficient Frontier, GBM Monte Carlo |
| **Safety** | Mixed or unclear mode indicators | Explicit `PAPER TRADING` vs `LIVE / SIMULATED / DISCONNECTED` indicators; zero broker order endpoints |

### Main Technical & Functional Contributions
1. **Binary Market-Data Ingestion**: Custom RFC-6238 TOTP generator (Windows BCrypt HMAC-SHA1) and SmartStream binary packet parser (51-byte LTP, 123-byte Quote, little-endian paise-to-INR conversion) with drift/staleness filtering.
2. **Hardened Local Persistence**: PBKDF2-SHA256 (600,000 iterations), SHA-256 hashed session tokens, `id_sequences` durable IDs, and single-transaction atomic order/fill/ledger/position writes.
3. **Strict Mode Integrity**: Clear separation between `PAPER TRADING` (execution) and `LIVE` / `SIMULATED` / `DISCONNECTED` (data feed), blocking synthetic ticks and mock price substitutions in `LIVE` mode.
4. **Isolated Quantitative Engine**: Read-only `PortfolioIntelligence` and cloned-state What-If / Stress / Rebalance / Monte Carlo / Efficient Frontier computations that never mutate live account state.

---

## 3. Concise Project Description (For Presentation / Academic Report)

> **MarketSim** is a full-stack Indian equity paper-trading and quantitative analytics platform developed in C++17, SQLite, and React/TypeScript. It bridges real-world market data and risk-free execution by streaming live NSE/BSE equity and index quotes from the Angel One SmartAPI WebSocket 2.0 into a local C++17 price-time priority matching engine. All user accounts, cash ledgers, orders, fills, and holdings are persisted atomically in SQLite (paise integer precision) with full restart recovery. Beyond order execution, MarketSim provides quantitative portfolio intelligence—including Sharpe/Sortino ratios, historical VaR/CVaR, drawdown analytics, HHI concentration, Markowitz Efficient Frontier optimization, and isolated What-If, stress-test, rebalancing, and Geometric Brownian Motion Monte Carlo simulations.
