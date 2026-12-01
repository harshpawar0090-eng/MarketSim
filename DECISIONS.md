# MarketSim — Architecture Decision Log

**Prepared:** 10 November 2026  
**Purpose:** Keep important choices visible so separate AI conversations do not silently reverse decisions.

Decision states:
- **Agreed direction:** explicitly selected by the project owner in conversation.
- **Recommended default:** proposed for implementation, but should be validated in a small technical spike.
- **Deferred:** deliberately not part of the initial scope.

## D-001 — Preserve the existing C++17 trading core

**Status:** Agreed direction  

Keep the existing Market, Trading, Broker, Execution, OrderBook, MatchingEngine, Portfolio, Risk, Analytics, Historical, Backtest and Simulation modules. Reuse their APIs where practical. Do not rewrite a working module merely to fit a new frontend.

**Reason:** The existing C++ implementation is the core course-project asset and already contains significant domain logic.

## D-002 — Target a browser-based frontend

**Status:** Agreed direction  

Move toward a modern web interface instead of continuing to expand the Qt Widgets UI. The Qt GUI may remain available during migration as a reference and fallback, but should be frozen/retired after the web interface reaches functional parity. Do not maintain two permanent UIs.

**Reason:** The owner wants a more advanced, flexible web interface inspired by NSE.

## D-003 — Keep the application backend and business logic in C++

**Status:** Agreed direction  

The existing C++17 core remains authoritative. The new application server/API layer should also be C++. The browser presentation layer may use TypeScript/JavaScript, HTML and CSS because those are the browser's native technologies.

**Reason:** Preserve the C++ course-project identity while enabling a modern web interface.

## D-004 — React + TypeScript + Vite for the web frontend

**Status:** Recommended default  

Use React, TypeScript and Vite, with a consistent component/styling system and financial charting libraries. Validate this choice against course constraints and the owner's development setup before creating a large frontend.

## D-005 — Drogon as the first C++ server-framework candidate

**Status:** Recommended default; Windows proof-of-concept required  

Test Drogon with the actual Windows compiler, dependency manager and CMake setup. Begin with a health endpoint and linking the existing core. Do not commit to a large Drogon migration until this succeeds.

## D-006 — SQLite for the initial single-user application

**Status:** Agreed direction / recommended default  

Use a local SQLite database for the first release. PostgreSQL is deferred until multi-user remote hosting is a real requirement.

**Reason:** One user, local-first operation and zero separate database-server cost are the current requirements.

## D-007 — One MarketSim user initially

**Status:** Agreed direction  

Keep an authentication screen, but do not implement public registration, multiple-user administration, multi-tenancy or a shared cloud service for the first release. Provision one local user securely.

## D-008 — Upstox is the first market-data integration candidate

**Status:** Agreed direction to investigate; not yet connected  

Use one Upstox developer/account connection controlled by the project owner, subject to current account eligibility, API terms and permitted personal paper-trading use. Keep the provider adapter replaceable. Angel One may be considered later as an alternative.

**Important:** An API key does not automatically grant public redistribution rights. Do not expose credentials in the browser or commit them to Git. Do not share the private feed with other users.

## D-009 — Real market data, simulated order execution

**Status:** Agreed direction  

External market prices may be used for quotes and valuation. MarketSim orders and fills remain simulated through the existing broker/risk/execution/matching/portfolio architecture. Never label a simulated fill as an exchange execution or submit real-money orders in the initial release.

## D-010 — Keep synthetic and historical modes

**Status:** Agreed direction  

Retain the current synthetic generator and historical replay for offline development, testing and demonstrations. Clearly label each data mode. In live mode, do not advance synthetic random ticks.

## D-011 — Persistence is foundational

**Status:** Agreed direction  

Persist the account, starting capital, cash movements, orders, fills, positions/projections, snapshots, watchlists and saved scenarios. The application must restore the same account after a full application and backend restart.

## D-012 — Keep a durable transaction ledger

**Status:** Recommended design rule  

Executed fills and cash movements should be durable records. Current positions are a projection that can be checked/rebuilt. Related trade, cash and position writes need transactional consistency and reconciliation tests.

## D-013 — No manual tick in live mode

**Status:** Agreed direction  

Live quote updates should arrive automatically from the provider feed. The manual/synthetic tick control may remain in simulation/replay/demo modes only.

## D-014 — Scenario Lab is the main differentiating feature

**Status:** Agreed direction on feature; terminology is deliberately conservative  

Extend the existing What-If module with isolated hypothetical trade/market scenarios and before/after account, cash, position, cost and risk comparisons. Describe it as a portfolio What-If scenario sandbox or portfolio impact analysis module. Do not claim world-first novelty or imply that a portfolio digital twin has never been implemented elsewhere.

## D-015 — Advanced quant features are later-phase work

**Status:** Deferred  

Monte Carlo simulation, efficient frontier, advanced covariance estimation and VaR/CVaR should follow only after reliable historical return data, metric definitions and validation tests exist.

## D-016 — No real-money trading in the initial release

**Status:** Agreed direction  

The product is an educational paper-trading application. No live broker order routing, exchange connectivity for execution or investment-advice claims.

## D-017 — Git is the collaboration source of truth

**Status:** Agreed direction  

Use feature branches, review diffs and merge tested work. Do not allow separate AI workspaces/accounts to edit the same working directory concurrently. Use separate Git worktrees or independent clones for parallel tasks.

## D-018 — One primary implementation agent; Claude is optional support

**Status:** Agreed workflow  

Antigravity is the primary local implementation environment because it works with the project workspace. Claude Free can be used selectively for difficult design questions or independent reviews, but a separate AI review is not required for every task. Avoid redundant review steps that consume usage without adding value.

## D-019 — Project documentation is the durable AI context

**Status:** Agreed direction  

The six Markdown files in the project root are the compact source of truth for project intent, architecture, current state, roadmap, decisions and handoff. New AI conversations should read them rather than depend on old chat history.

## D-020 — No usage-limit circumvention as a project dependency

**Status:** Operating rule  

Use each AI service under its applicable account and usage terms. Do not make account rotation or identity switching to bypass usage limits part of the development plan. Better task sizing, local tooling and context files are the preferred efficiency mechanisms.

## Open decisions (must be resolved by a small test or explicit owner choice)

1. Does Drogon build cleanly in the current Windows environment? If not, evaluate another C++ HTTP framework before broad adoption.
2. Which Upstox API product/account flow is eligible and permitted for the intended paper-trading data use?
3. Which instruments and quote fields are actually required in the first release?
4. What is the project's canonical currency and starting-cash amount? The archive contains differing old documentation/configuration defaults; standardise to INR only after checking current code and desired account setup.
5. What monetary precision/rounding policy will SQLite persistence and Indian charges use?
6. How will provider quote updates map to the existing market/instrument model without allowing random synthetic ticks to overwrite live prices?
7. Which exact React charting library and table components best fit the implemented UI?
8. What minimal password/session strategy is appropriate for a localhost-only application?
