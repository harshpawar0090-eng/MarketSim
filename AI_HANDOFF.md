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

**Task:** Phase 2A — SQLite Database Foundation complete.  
Next task: Phase 2B — Single-user authentication and schema migration for users/accounts (see ROADMAP.md).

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

- The root CMake file is `cmakelists.txt` (lowercase); Windows is case-insensitive so this works, but a cross-platform/CI fix is deferred.
- The existing test sources in `TESTS/` have no CMake test targets; they were prebuilt. Add proper CTest targets in a future task.
- Drogon requires vcpkg for the MinGW toolchain. Install vcpkg before Phase 2 if Drogon is preferred over cpp-httplib long-term. See DECISIONS.md D-005.
- Upstox API credentials/account are not yet connected. Confirm current access and data-use terms before integration.
- Decide INR account currency and starting capital consistently; older documents/configuration contain differing defaults.

---

## 10. Phase 2A handoff record

```text
Date: 11 November 2026
Task/phase: Phase 2A — SQLite Database Foundation
Branch: feature/marketsim-upgrade
Commit (if any): pending owner review (do not commit changes per prompt)
Files changed:
  Created:
    backend/vendor/sqlite/sqlite3.c         (official amalgamation v3.54.1)
    backend/vendor/sqlite/sqlite3.h         (official amalgamation header v3.54.1)
    backend/vendor/sqlite/sqlite3ext.h      (extension header)
    backend/vendor/sqlite/README.md         (provenance, URL, version, SHA3-256)
    backend/db/db_config.h                  (DatabaseConfig & resolveDatabasePath)
    backend/db/db_config.cpp                (stable path resolution logic)
    backend/db/database.h                   (Database connection & lifecycle)
    backend/db/database.cpp                 (SQLite execution, pragmas, WAL, schema version)
    backend/db/transaction.h                (RAII Transaction guard)
    backend/db/transaction.cpp              (commit and auto-rollback on destruction)
    TESTS/db_smoke_tests.cpp                (comprehensive 8-part smoke test suite)
  Modified:
    .gitignore                              (ignored data/, *.db, *.db-wal, *.db-shm, *.db-journal)
    cmakelists.txt                          (enabled C language: LANGUAGES CXX C)
    backend/CMakeLists.txt                  (added sqlite3, marketsim_db, db_smoke_tests targets)
    backend/server_main.cpp                 (integrated Database connection into backend startup)
    CURRENT_STATE.md                        (updated database capability & test results)
    AI_HANDOFF.md                           (this file)
Implementation summary:
  - Vendored official SQLite 3.54.1 amalgamation from sqlite.org.
  - Enabled C language in root CMakeLists without changing C++17 settings.
  - Created sqlite3 static library target with thread-safety and extension flags.
  - Created marketsim_db static library target providing:
      - Connection management and RAII lifecycle
      - Automatic parent directory creation
      - Automatic foreign-key constraint enforcement (PRAGMA foreign_keys = ON)
      - Write-Ahead Logging (WAL) and synchronous = NORMAL for disk databases
      - Sensible busy timeout (default 5000ms)
      - Schema version management via PRAGMA user_version
      - Safe RAII Transaction class with automatic rollback on uncommitted destruction
      - Stable database path resolution independent of working directory (default: data/marketsim.db)
  - Integrated marketsim_db into marketsim_backend; logs connection, SQLite version, schema version on startup.
  - Preserved existing HTTP health endpoints: GET /api/health and /api/v1/health return {"status":"ok","application":"MarketSim"}.
  - Ensured database files (*.db, *.db-wal, *.db-shm, data/) are excluded from Git.
Build command and result:
  cd build
  cmake .. -G "MinGW Makefiles" ^
    -DCMAKE_CXX_COMPILER="C:/Qt/Tools/mingw1310_64/bin/c++.exe" ^
    -DCMAKE_C_COMPILER="C:/Qt/Tools/mingw1310_64/bin/gcc.exe" ^
    -DCMAKE_MAKE_PROGRAM="C:/Qt/Tools/mingw1310_64/bin/mingw32-make.exe" ^
    -DCMAKE_PREFIX_PATH="C:/Qt/6.12.0/mingw_64" ^
    -DMARKETSIM_BUILD_BACKEND=ON
  mingw32-make marketsim_backend db_smoke_tests marketsim marketsim_gui
  Result: 100% built for all targets with 0 errors.
Test commands and exact results:
  build\backend\db_smoke_tests.exe:
    [Test 1] Stable path resolution: PASS
    [Test 2] In-memory database & SQLite version check (3.54.1): PASS
    [Test 3] File database, auto directory creation & schema version (user_version = 1): PASS
    [Test 4] Foreign key enforcement (violations rejected, valid inserted): PASS
    [Test 5] Transactions (commit, RAII auto-rollback, explicit rollback): PASS
    [Test 6] Reopening database & persistence verification: PASS
    Result: 34 checks, 0 failed — ALL DATABASE SMOKE TESTS PASSED
  Existing test suites:
    phase3_tests.exe:       106 checks, 0 failed — PASSED
    phase3_stop_tests.exe:  186 checks, 0 failed — PASSED
    phase4_tests.exe:       163 checks, 0 failed — PASSED
    phase5_tests.exe:       249 checks, 0 failed — PASSED
    Total: 738 checks, 0 failed across all suites.
  HTTP Health endpoint check:
    GET http://127.0.0.1:8080/api/health    → HTTP 200 {"status":"ok","application":"MarketSim"}
    GET http://127.0.0.1:8080/api/v1/health → HTTP 200 {"status":"ok","application":"MarketSim"}
Known limitations/issues:
  - Phase 2A establishes database connection and plumbing only. Business tables (users, orders, etc.)
    are intentionally deferred to Phase 2B+ per strict boundaries.
Next recommended task:
  Phase 2B — Single-user authentication schema, password hashing, and user persistence.
```

```text
Date: 11 November 2026
Task/phase: Phase 1 — C++ backend proof-of-concept
Branch: feature/marketsim-upgrade
Commit (if any): pending owner review
Files changed:
  Created:
    backend/CMakeLists.txt
    backend/server_main.cpp
    backend/api/health_handler.h
    backend/vendor/httplib/httplib.h  (downloaded, MIT, cpp-httplib v0.18.x)
  Modified:
    cmakelists.txt  (added add_subdirectory(backend) under MARKETSIM_BUILD_BACKEND option)
    CURRENT_STATE.md  (updated HTTP backend row, test results)
    AI_HANDOFF.md  (this file)
Implementation summary:
  Added marketsim_backend executable target.
  Uses cpp-httplib (single-header, MIT, vendored) — zero external dependencies.
  Serves GET /api/health and GET /api/v1/health returning JSON.
  Links marketsim_core static library — backend has access to all existing C++ business logic.
  CMake auto-copies MinGW runtime DLLs (libgcc_s_seh-1, libstdc++-6, libwinpthread-1)
  next to the exe after build, so no PATH change is needed to run it.
  Existing targets (marketsim, marketsim_gui) are unchanged.
Build command and result:
  cd build
  cmake .. -G "MinGW Makefiles" ^
    -DCMAKE_CXX_COMPILER="C:/Qt/Tools/mingw1310_64/bin/c++.exe" ^
    -DCMAKE_MAKE_PROGRAM="C:/Qt/Tools/mingw1310_64/bin/mingw32-make.exe" ^
    -DCMAKE_PREFIX_PATH="C:/Qt/6.12.0/mingw_64" ^
    -DMARKETSIM_BUILD_BACKEND=ON
  mingw32-make marketsim_backend
  Result: [100%] Built target marketsim_backend — 0 errors, 0 warnings
Run command:
  cd build\backend
  .\marketsim_backend.exe
  (optional) set MARKETSIM_HOST=127.0.0.1 and MARKETSIM_PORT=8080 to override defaults
Test commands and exact results:
  curl http://127.0.0.1:8080/api/health     → 200 {"status":"ok","application":"MarketSim"}
  curl http://127.0.0.1:8080/api/v1/health  → 200 {"status":"ok","application":"MarketSim"}
  Existing test suites (all 4):
    phase3_tests.exe       106 checks, 0 failed — PASSED
    phase3_stop_tests.exe  186 checks, 0 failed — PASSED
    phase4_tests.exe       163 checks, 0 failed — PASSED
    phase5_tests.exe       249 checks, 0 failed — PASSED
    Total: 704 checks, 0 failed
Known limitations/issues:
  - cpp-httplib is a Phase 1 PoC framework. Drogon is the D-005 preferred candidate
    but requires vcpkg + MinGW package builds. Install vcpkg before committing to Drogon.
  - marketsim_backend is single-threaded (cpp-httplib default). Adequate for PoC.
    Multi-threading available via CPPHTTPLIB_THREAD_POOL_COUNT if needed.
  - No authentication, no SQLite, no React — deferred to Phases 2 and 3.
Next recommended task:
  Phase 2 — Install vcpkg for MinGW, add SQLite3, design schema, implement
  single-user auth and durable account/cash/order/fill/position persistence.
```
