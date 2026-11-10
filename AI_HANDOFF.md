# MarketSim — AI Handoff

**Prepared:** 10 November 2026  
**Current phase:** Project documentation and safe workspace setup  
**Implementation status in this handoff:** No source code has been changed by this documentation preparation.

## 1. Read these files first

1. `PROJECT_OVERVIEW.md` — project purpose, scope and product boundaries.
2. `ARCHITECTURE.md` — current C++ modules and planned web/backend architecture.
3. `CURRENT_STATE.md` — what was found in the supplied source archive and what remains unverified.
4. `ROADMAP.md` — ordered phases, priorities and exit criteria.
5. `DECISIONS.md` — agreed directions, recommended defaults and deferred items.
6. `AI_HANDOFF.md` — this file; current task and collaboration rules.

The actual source code remains authoritative. If a statement in these files disagrees with the live working tree, inspect the code, explain the discrepancy and update the documentation. Do not silently assume that the uploaded ZIP is identical to the current Antigravity workspace.

## 2. Current project understanding

MarketSim is an existing C++17 educational paper-trading system. The supplied archive includes a substantial market/trading core, broker, order book, matching engine, execution service, risk/margin/short support, portfolio accounting, portfolio intelligence, historical CSV data/replay, backtesting, What-If scenario classes and a Qt 6 GUI.

The target is a single-user, local-first web application:

- C++17 core and C++ backend.
- React + TypeScript web frontend (recommended default).
- SQLite persistence initially.
- Login screen for one local user.
- One authorised market-data connection, initially Upstox candidate.
- Real quotes, simulated order execution.
- Automatic updates in live mode; synthetic/manual ticks retained only for demo/replay modes.
- Full persistent cash/order/fill/position/transaction history.
- Portfolio analytics and an expanded What-If scenario sandbox.

Do not add public multi-user infrastructure, real-money trading, derivatives or a second permanent Qt frontend unless the owner changes scope.

## 3. Snapshot caveat and Git safety

In the supplied `MARKET_SIM(2).zip` archive, the Git metadata showed branch `main` at `27e3665`, tracking `origin/main`, with 74 modified tracked files and one untracked `ProjectContext/` directory. This may not match the live local workspace shown in Antigravity.

Before any implementation:

1. Run only `git status --short --branch` and inspect the result.
2. Do not run `git reset --hard`, `git clean`, force checkout or destructive cleanup.
3. Do not run `git add .` or commit all changes blindly.
4. If the live tree has uncommitted work, preserve a complete backup and inspect the changes before creating a baseline branch/commit.
5. Do not delete `ProjectContext/` until its role is confirmed.

## 4. AI collaboration rules

- Antigravity is the primary implementation agent because it has local workspace access.
- A new Antigravity chat does not automatically inherit the previous conversation's reasoning, but the selected workspace gives it access to project files. It should read the six context files and inspect only the source files relevant to its assigned task.
- Do not ask Antigravity to perform a large, redundant whole-project review before every task.
- Claude Free is optional for difficult architecture questions, algorithm checks or selective independent review. It is not a required approval gate for every change.
- One agent/workspace edits a given set of files at a time.
- For genuine parallel work, use separate Git worktrees or separate clones on separate branches. Never let two agents edit the same working directory concurrently.
- Account switching is not a project architecture. Follow each service's current usage terms; do not rely on creating/rotating accounts to circumvent usage limits.
- Prefer short, bounded implementation tasks with clear acceptance criteria.

## 5. Per-task implementation protocol

For each task, Antigravity should:

1. Read the relevant context documents.
2. Inspect the specific existing classes/files involved.
3. State a concise implementation plan before making broad changes.
4. Preserve existing interfaces and architecture unless a change is necessary and explained.
5. Implement one bounded feature.
6. Build the affected target(s).
7. Run relevant tests and report the exact commands/results.
8. Inspect and summarise `git diff`.
9. Update `CURRENT_STATE.md`, `ROADMAP.md` and/or `AI_HANDOFF.md` when the state changes.
10. Commit only the files for the completed task after the owner has approved the diff.

Do not claim tests passed if they were not run. Do not invent API results or market data.

## 6. Current task

**Task:** Add these six context documents to the root of the actual local `MARKET_SIM` workspace, then establish safe Git awareness. No code feature is authorised yet.

Expected steps:

1. Confirm the workspace root.
2. Read the six Markdown files.
3. Run `git status --short --branch` only.
4. Report the current branch and whether the working tree is clean/dirty, including names of untracked paths.
5. Compare the local tree with the snapshot notes only if an obvious mismatch matters; do not perform a full source audit.
6. Make no source-code changes and no commits in this task.

After this, the owner will assign Phase 0/Phase 1 implementation work.

## 7. Handoff update template

Append/update this section after each completed development task:

```text
Date:
Task/phase:
Branch:
Commit (if any):
Files changed:
Implementation summary:
Build command and result:
Test commands and exact results:
Known limitations/issues:
Next recommended task:
```

## 8. Current blockers/open questions

- The exact live Antigravity working-tree status has not been checked in this chat.
- The supplied archive's CMake file is lowercase `cmakelists.txt`; verify on the actual Windows workspace and consider the conventional `CMakeLists.txt` name as a separate portability fix.
- The root CMake file in the supplied snapshot does not define explicit test targets for the existing test source files.
- A Drogon Windows proof-of-concept is needed before committing to that backend framework.
- Upstox API credentials/account are not yet connected. Confirm current access and data-use terms before integration.
- Decide INR account currency and starting capital consistently; older documents/configuration contain differing defaults.
