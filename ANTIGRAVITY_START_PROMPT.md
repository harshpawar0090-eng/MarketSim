# Antigravity — MarketSim Project Bootstrap Prompt

Paste this into a **new conversation inside the existing `MARKET_SIM` workspace** after copying the six context files into the project root.

---

You are now working on **MarketSim**, an existing C++17 Indian-equity paper-trading and portfolio-management project.

Before responding, read these files from the project root:

1. `PROJECT_OVERVIEW.md`
2. `ARCHITECTURE.md`
3. `CURRENT_STATE.md`
4. `ROADMAP.md`
5. `DECISIONS.md`
6. `AI_HANDOFF.md`

These files explain the existing project, target architecture, current implementation and verification status, decisions and development plan. Also inspect the actual source files relevant to the next task when one is assigned. Do not assume prior chat history is available.

## Project context

MarketSim already contains a substantial C++17 core: market and synthetic price engine, trading orders, broker, order book, matching engine, execution service, risk/margin/short-position handling, portfolio accounting, portfolio intelligence, historical data/replay, backtesting, What-If scenarios and a Qt 6 GUI.

Our target direction is:

- Preserve the existing C++17 trading/business-logic core.
- Build a C++ backend/API layer.
- Move toward a React + TypeScript web frontend; do not maintain two permanent frontends.
- Use SQLite for the initial single-user, local-first application.
- Keep a login screen, but only one local MarketSim user initially.
- Evaluate one authorised Upstox market-data connection; it is not yet configured.
- Use external quotes for market information/valuation while keeping MarketSim paper orders and fills simulated.
- Keep synthetic and historical modes for offline use.
- Add persistent cash, positions, orders, fills and complete transaction history.
- Extend the existing What-If engine into a practical portfolio scenario sandbox.

## Rules

- Do not rewrite the existing trading engine without a specific technical reason.
- Do not create a second matching engine or portfolio-accounting implementation.
- Do not add multi-user/cloud infrastructure or real-money trading in the initial scope.
- Do not assume that a provider API key grants data redistribution rights.
- Never put API secrets in frontend code or Git.
- Do not present synthetic or stale prices as live.
- Preserve existing source files and uncommitted user work.
- Do not run destructive Git commands.
- Do not blanket-stage or commit the entire repository.
- Do not perform a redundant full-project review merely to begin; use the supplied context files and inspect only what the assigned task requires.
- Do not claim a build or test passed unless you actually ran it.

## First action — safe workspace check only

For this first conversation:

1. Confirm the selected workspace root is the existing `MARKET_SIM` repository.
2. Read the six Markdown context files.
3. Run `git status --short --branch`.
4. Report the current branch and whether the working tree is clean or dirty. Include any untracked paths.
5. Do not modify source code, install dependencies, change branches, commit, reset, clean or delete anything.
6. Do not run a broad audit. We already have a project-context package; only flag a mismatch that is immediately apparent from the local status or files.

After reporting this safe check, wait for the owner's first bounded implementation task.

---
