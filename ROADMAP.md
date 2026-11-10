# MarketSim — Development Roadmap

**Planning baseline:** 10 November 2026  
**Scope:** Single-user local-first C++ paper-trading platform with a modern web frontend

## Roadmap rules

- Build in vertical, testable increments.
- Preserve the existing C++17 core and its execution/accounting boundaries.
- Do not start a feature until its dependencies and acceptance criteria are clear.
- Do not treat every idea in the earlier feature catalogue as a release commitment.
- No real-money order routing or public multi-user deployment in the initial scope.
- Only claim a feature is complete after it is implemented, built and tested.

## Priority definitions

- **P0 — Foundation:** required before the new application can be trusted.
- **P1 — Core product:** needed for the first usable web-based MarketSim.
- **P2 — Differentiators:** strong project value after the core is stable.
- **P3 — Advanced extension:** technically useful but not a launch blocker.
- **Deferred:** explicitly not in the initial release.

## Phase 0 — Protect and baseline the existing repository (P0)

### Tasks

1. Open the latest local project in Antigravity.
2. Run `git status --short --branch` and inspect the current branch.
3. Check whether the actual local tree matches the supplied ZIP snapshot.
4. Preserve all user changes and untracked files; make a separate backup before any Git operation that could alter the working tree.
5. Inspect `git diff --stat` and untracked paths; do not blanket-stage or discard them.
6. Verify the root CMake filename and path casing on the actual Windows environment.
7. Run the existing C++ build and current tests using the correct local toolchain; record exact commands and outputs.
8. Add/update the six project context files and ensure they match the actual local repository.
9. Add suitable ignore rules for frontend dependencies/build outputs, SQLite files, local credentials and secrets.
10. Create a safe feature branch after the current working tree has been preserved and understood.

### Exit criteria

- A recoverable baseline exists.
- No user changes have been lost.
- Current build/test status is known.
- The project docs describe the actual local code rather than an old snapshot.

## Phase 1 — C++ backend proof of concept (P0)

### Tasks

1. Confirm the current compiler and CMake generator.
2. Evaluate Drogon with the existing Windows environment.
3. Create a minimal server target without modifying existing trading algorithms.
4. Add `GET /api/v1/health`.
5. Link the existing `marketsim_core` library.
6. Add a minimal read-only market or portfolio endpoint using existing services.
7. Verify that the console/Qt targets still build.
8. Document the run command and server lifecycle.

### Exit criteria

- C++ backend builds on the project owner's machine.
- Health endpoint responds locally.
- One endpoint can read real state from the existing core.
- Existing core regression tests remain green.

**Gate:** If Drogon causes disproportionate Windows setup difficulty, stop and evaluate a simpler C++ HTTP option before building more services.

## Phase 2 — SQLite persistence and single-user authentication (P0)

### Tasks

1. Add SQLite dependency and database initialisation/migrations.
2. Implement one local user setup and login/logout.
3. Hash passwords; never store plaintext.
4. Define account and starting-cash configuration.
5. Persist orders and fills.
6. Persist cash-ledger events.
7. Persist/rebuild current positions.
8. Persist portfolio snapshots and settings.
9. Persist watchlists if they are used by the first UI.
10. Define atomic transaction boundaries and recovery/reconciliation behaviour.
11. Implement startup restoration.
12. Add backup/export mechanism.

### Exit criteria

- Buy and sell activity survives full application/backend restart.
- Cash, positions, orders and fills reconcile.
- Re-running a settlement does not duplicate financial entries.
- Failed persistence does not silently leave memory and database in inconsistent states.
- Login works for the one configured user.

## Phase 3 — Web frontend foundation and first vertical slice (P0/P1)

### Target stack

React + TypeScript + Vite, Tailwind CSS, a small accessible component system, and a financial charting library. The browser must communicate with the C++ backend rather than reimplementing financial rules.

### Tasks

1. Scaffold frontend in a clearly separated directory.
2. Add routing and shared app layout.
3. Implement login screen.
4. Implement session restore/logout.
5. Implement Dashboard using real API responses.
6. Implement Portfolio overview and positions.
7. Implement Orders and Trade History.
8. Implement a basic Trading ticket and confirmation flow.
9. Add loading, empty, error and disconnected states.
10. Add desktop-responsive layout and polished design system.

### Exit criteria

- User can log in, see saved account state, place a paper order, view its outcome and refresh/reopen the browser without losing persisted data.
- Frontend displays no fabricated data as live data.

## Phase 4 — Market-data provider adapter and automatic updates (P1)

### Tasks

1. Create a provider-neutral market-data interface after inspecting current `Market` and `Quote` APIs.
2. Confirm Upstox account/API eligibility and the permitted use of its data for this personal paper-trading project.
3. Implement authentication/token lifecycle securely on the backend.
4. Implement WebSocket connection and provider message decoding.
5. Map provider instruments to MarketSim instruments.
6. Validate timestamps, duplicate/out-of-order updates and malformed prices.
7. Update market quote state via an explicit core API.
8. Broadcast updates to the browser via WebSocket.
9. Add feed status, last-update timestamp and stale-price indicator.
10. Add reconnect logic and rate-limit/error handling.
11. Retain synthetic/historical modes for offline use.
12. Ensure live mode does not also advance random synthetic ticks.

### Exit criteria

- Live quotes update automatically while the feed and market session are available.
- Disconnection is visible and does not masquerade as live data.
- The application continues in clearly labelled offline/demo mode when disconnected.
- Simulated orders remain simulated and are never sent to an exchange.

## Phase 5 — Trading realism and account reporting (P1/P2)

### Tasks

1. Audit the existing fill, liquidity, partial-fill and slippage behaviour.
2. Add a configurable Indian equity transaction-cost engine.
3. Keep rate schedules configurable and dated; do not hardcode rates without an effective date/source.
4. Show an itemised estimate before order placement and actual simulated charges after fills.
5. Reconcile charges, cash and realised P&L.
6. Add filters for orders/trades by symbol, side, date, type and status.
7. Add CSV export and a concise account statement.
8. Improve daily and historical P&L snapshots.
9. Add price/portfolio alerts only after the update pipeline is reliable.

### Exit criteria

- Costs are visible and included consistently in cash and P&L.
- Partial fills produce correct quantities, cash entries and per-fill costs.
- Trade history can be exported and reconciled.

## Phase 6 — Portfolio analytics (P2)

### Build order

1. Sector and stock allocation/concentration views (reuse existing analytics).
2. Historical portfolio value and drawdown charts (reuse snapshots).
3. Return series and volatility.
4. Benchmark comparison and beta, once benchmark data is reliable.
5. Correlation matrix, once aligned historical returns exist.
6. Sharpe and Sortino ratios, with documented risk-free-rate and sampling assumptions.
7. Historical VaR/CVaR only after the return-data and methodology are validated.
8. Risk/return contribution and explainable warnings.

### Exit criteria

- Every metric has a defined formula, period, data source and handling of missing data.
- UI can explain what the metric means and does not imply a guarantee.

## Phase 7 — What-If scenario sandbox (P2, primary project differentiator)

### Build order

1. Add a dedicated Scenario Lab UI page.
2. Keep the real portfolio immutable during scenario execution.
3. Add cloned simulation state for cash and positions.
4. Add hypothetical buy/sell/rebalance actions.
5. Add stock, sector, index and combined shocks.
6. Calculate hypothetical cash, holdings, portfolio value and P&L.
7. Include configured transaction costs.
8. Reuse the existing execution/liquidity model where technically sound; label assumptions.
9. Compare exposure, concentration, drawdown/risk and holdings before/after.
10. Save and compare scenarios.
11. Add historical stress scenarios using valid historical data.

### Exit criteria

- A scenario cannot mutate the actual portfolio, ledger, orders or account balance.
- A scenario result can be reproduced from its saved inputs and data snapshot.
- Assumptions, timestamps and limitations are visible.

## Phase 8 — Advanced quantitative extensions (P3)

Implement only after the analytics/data foundation is stable:

- Monte Carlo simulation.
- Efficient frontier / portfolio optimisation.
- More advanced covariance estimation.
- Historical and parametric VaR/CVaR comparisons.
- Strategy comparison and expanded backtest analytics.
- Counterfactual trade review as a small journal feature.

These require aligned historical returns, defensible assumptions and careful tests. They are not checkboxes to add superficially.

## Deferred scope

Do not include in the initial release unless the owner explicitly changes scope:

- Real broker order execution.
- Public multi-user accounts and admin dashboard.
- Shared/redistributed broker market-data feed.
- Full NSE/BSE exchange order-book replication.
- Derivatives/F&O trading terminal.
- SLB delivery short-selling implementation.
- AI buy/sell recommendations or predictive claims.
- Multiple permanent frontends (Qt and React).
- IPO/corporate-news/financial-results portals that require additional data agreements and sources.

## Suggested first usable release (MVP)

The first release should contain: login, SQLite persistence, C++ API, React dashboard, market watch, manual/automatic quote mode separation, paper order entry using the existing execution pipeline, cash/positions, full order/trade history, P&L and a basic What-If shock page. Advanced quantitative modules can follow.
