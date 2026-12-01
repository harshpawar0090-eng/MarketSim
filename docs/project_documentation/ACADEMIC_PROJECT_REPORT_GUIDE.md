# MarketSim — B.Tech Computer Engineering Academic Project Report Guide

This guide provides a complete, university-ready B.Tech Computer Engineering project report structure tailored to MarketSim. For each section, it specifies what to include and maps directly to the verified MarketSim documentation in `docs/project_documentation/`.

---

## 1. Front Matter

| Section | Required Content | MarketSim Reference |
|---|---|---|
| **Title Page** | Project Title (*MarketSim: Hybrid Live-Data Paper Trading & Portfolio Risk Intelligence Platform*), Degree (B.Tech CSE/CE), Team Members (4), Roll Numbers, Guide Name, Department, Institution, Academic Year. | `FOUR_MEMBER_TEAM_ALLOCATION.md` |
| **Certificate & Declaration** | Standard institutional certificate signed by Guide/HOD and originality declaration signed by all 4 team members. | `FOUR_MEMBER_TEAM_ALLOCATION.md` |
| **Acknowledgement** | Thanks to project guide, department faculty, and open-source/API ecosystems (SQLite, cpp-httplib, React, Vite, Angel One SmartAPI). | — |
| **Abstract** | 200–300 word summary covering problem, hybrid live/simulated architecture (C++17 + SQLite + React), key quantitative features (order matching, VaR/CVaR, Monte Carlo, Markowitz Efficient Frontier), and verified test totals (585 C++ checks + clean Vite build). | `PROJECT_INTRODUCTION.md`, `TESTING_AND_VERIFICATION.md` |

---

## 2. Core Chapters

### Chapter 1: Introduction and Problem Statement
- **What to include**: Context of retail paper trading in India (NSE/BSE), limitations of demonstration-only simulators, lack of integrated risk/analytics tools in basic simulators, and project scope.
- **Primary References**: `PROJECT_INTRODUCTION.md`, `FEATURES_AND_FUNCTIONALITY.md`

### Chapter 2: Objectives and Motivation
- **What to include**: Combining genuine live market ticks (Angel One SmartAPI SmartStream v2) with deterministic local paper execution, integer-paise financial precision, strict `LIVE`-mode data integrity (no silent mock fallbacks), and quantitative portfolio risk analysis.
- **Primary References**: `PROJECT_INTRODUCTION.md`, `ADVANTAGES_AND_LIMITATIONS.md`

### Chapter 3: Literature Review Guidance
- **What to include**: Survey of (a) electronic order book matching (price-time priority), (b) Modern Portfolio Theory (Markowitz Mean-Variance Optimization), (c) risk metrics (Sharpe, Sortino, Historical/Parametric VaR & CVaR, Herfindahl-Hirschman Index), and (d) Geometric Brownian Motion (GBM) Monte Carlo simulation.
- **Important**: Cite only verified textbooks, papers, or official API specifications you personally consult; do not fabricate citations or experimental comparisons.
- **Primary References**: `FINANCIAL_ALGORITHMS.md`

### Chapter 4: Existing System vs. Proposed System
- **What to include**: Comparison table contrasting generic static-data paper-trading apps against MarketSim's dual-mode (`LIVE` / `SYNTHETIC`) C++17 + SQLite WAL + React architecture, highlighting strict `LIVE`-mode unavailability states and atomic order-fill persistence.
- **Primary References**: `PROJECT_INTRODUCTION.md`, `ADVANTAGES_AND_LIMITATIONS.md`

### Chapter 5: Requirements Analysis
- **What to include**:
  - **Functional Requirements**: Single-user setup/auth, live & simulated quotes, 6 order types (`MARKET`, `LIMIT`, `STOP`, `STOP_LOSS`, `TAKE_PROFIT`, `STOP_LIMIT`), portfolio valuation, risk analytics, scenario lab, Monte Carlo, Efficient Frontier.
  - **Non-Functional Requirements**: Security (PBKDF2 600k, SHA-256 session tokens), durability (`synchronous=FULL`, integer paise), responsiveness, Windows C++17 / Node.js build environment.
- **Primary References**: `FEATURES_AND_FUNCTIONALITY.md`, `SECURITY_ARCHITECTURE_AND_THREAT_MODEL.md`, `USER_AND_SETUP_GUIDE.md`

### Chapter 6: System Architecture and Technology Stack
- **What to include**: Layered architecture (`marketsim_core`, `backend` services/HTTP/WS, SQLite, React frontend), component diagram, class diagram, and key sequence diagrams.
- **Primary References**: `TECH_STACK_AND_ARCHITECTURE.md`, `UML_AND_SEQUENCE_DIAGRAMS.md`, `COMPLETE_API_REFERENCE.md`, `OOP_AND_DESIGN_PATTERNS.md`

### Chapter 7: Database Design
- **What to include**: ER diagram, 11-table schema (`app_user`, `sessions`, `account`, `cash_ledger`, `instruments`, `nse_instruments`, `positions`, `orders`, `fills`, `portfolio_snapshots`, `id_sequences`), v1→v2→v3 migrations, WAL mode, and RAII `db::Transaction`.
- **Primary References**: `DATABASE_DOCUMENTATION.md`, `DATABASE_DATA_DICTIONARY.md`

### Chapter 8: Implementation and Algorithms
- **What to include**: Vertical-slice module walkthroughs, OOP patterns (`Scenario`, `Strategy`, `MarketDataProvider`, `Broker`, `db::Transaction`), order matching, portfolio valuation formulas, NSE session/holiday calendar, and quantitative algorithms.
- **Primary References**: `SYSTEM_WORKFLOWS.md`, `FINANCIAL_ALGORITHMS.md`, `OOP_AND_DESIGN_PATTERNS.md`, `COMPLETE_FILE_REFERENCE.md`

### Chapter 9: Testing and Results
- **What to include**: Unit, integration, hardening, database, and HTTP API test coverage (585/585 passing C++ checks across 7 executables; ESLint + TypeScript + Vite production build passing) and observed SQLite/PBKDF2 benchmarks.
- **Primary References**: `TESTING_AND_VERIFICATION.md`, `PERFORMANCE_BENCHMARKS_AND_PROFILING.md`

### Chapter 10: Demonstration and Screenshots
- **What to include**: Captured screenshots from a live local run of: (1) Setup/Login, (2) Dashboard (`LIVE` vs `SYNTHETIC` mode indicators), (3) Markets & Live Indices, (4) Trade Order Ticket, (5) Portfolio & Ledger, (6) Analytics & Efficient Frontier, (7) Scenario Lab & Monte Carlo.
- **Primary References**: `USER_AND_SETUP_GUIDE.md`, `FEATURES_AND_FUNCTIONALITY.md`

### Chapter 11: Advantages, Limitations, and Future Scope
- **What to include**:
  - **Advantages**: Sub-millisecond C++ matching, integer-paise accounting, WAL durability, real NSE/BSE live stream integration, transparent `LIVE`-mode diagnostics.
  - **Known Limitations (Documented Honestly)**: `/api/v1/backtest` not wired in `server_main.cpp`, correlation matrix `available: false`, OHLC returns `[]` in `LIVE` mode, watchlists local-only, 2026-only NSE holiday table, Windows-only crypto/HTTP APIs.
  - **Future Scope**: Wiring backtest REST routes, per-symbol historical OHLC persistence, multi-year NSE holiday calendar updates, cross-platform OpenSSL/POSIX abstraction, and TLS/CORS hardening.
- **Primary References**: `ADVANTAGES_AND_LIMITATIONS.md`, `SECURITY_ARCHITECTURE_AND_THREAT_MODEL.md`

### Chapter 12: Conclusion and References
- **What to include**: Summary of engineering outcomes and properly formatted IEEE/APA citations for tools and standards actually used (SQLite, C++17 ISO standard, React, Angel One SmartAPI v2 docs, RFC 6238 TOTP, NIST PBKDF2).

---

## 3. Appendices
- **Appendix A**: Complete File Inventory (`COMPLETE_FILE_REFERENCE.md`)
- **Appendix B**: REST & WebSocket API Summary (`COMPLETE_API_REFERENCE.md`)
- **Appendix C**: Four-Member Vertical-Slice Ownership Matrix (`FOUR_MEMBER_TEAM_ALLOCATION.md`)
- **Appendix D**: Setup & Troubleshooting Checklist (`USER_AND_SETUP_GUIDE.md`, `TROUBLESHOOTING_AND_OPERATIONS_RUNBOOK.md`)
