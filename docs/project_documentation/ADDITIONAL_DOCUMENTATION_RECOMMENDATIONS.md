# MarketSim — Additional Documentation Recommendations (Part C)

Below are suggested follow-on documents that could be added to `docs/project_documentation/`. Per instructions, **no additional documents have been created**—awaiting your approval.

---

## Ranked Recommendations (By Usefulness for Evaluation & Engineering)

### 1. Complete REST & WebSocket API Reference *(Rank #1 — Highest Usefulness)*
- **What it contains**: Full specification of all endpoints in `backend/api/v1/*.h` and `/ws/quotes` (HTTP method, path, auth requirement, request JSON schema, status codes, exact response JSON examples, error codes).
- **Why useful**: Replaces the older `REST_API.md` with an up-to-date reference covering Phase 2/3 market-status, index, analytics, and simulation endpoints.
- **Code support**: Fully supported by existing `backend/api/v1/*.h` and `server_main.cpp`; requires no extra investigation beyond formatting.

### 2. OOP Concepts & Design Patterns Guide (With Source Examples) *(Rank #2 — High Academic/Viva Value)*
- **What it contains**: Concrete C++17 examples of Encapsulation (`Portfolio`, `OrderBook`), Inheritance & Polymorphism (`simulation::Scenario` hierarchy, `backtest::Strategy`, `IMarketDataProvider`), RAII (`db::Transaction`), Facade (`Broker`, `AppState`), Observer/Callback (`QuotePipeline` listeners), and Strategy Pattern.
- **Why useful**: Directly answers common university OOP viva questions using exact MarketSim classes and line references.
- **Code support**: Fully supported by current C++ source files.

### 3. UML Class & Sequence Diagrams *(Rank #3 — High Report/Presentation Value)*
- **What it contains**: Mermaid/UML class diagrams for `marketsim_core` and `marketsim_services`, plus detailed sequence diagrams for Login, Paper Order Placement + Atomic DB Commit, and Live SmartStream Tick Ingestion.
- **Why useful**: Ready-to-embed visual diagrams for academic project reports and slides.
- **Code support**: Fully supported by current source code.

### 4. Database Data Dictionary *(Rank #4)*
- **What it contains**: Column-by-column table definitions, data types, units (paise vs INR, UTC epoch), constraints (`CHECK`, `UNIQUE`, `FOREIGN KEY`), and index purposes for all 11 SQLite tables.
- **Why useful**: Deep reference for database design evaluation.
- **Code support**: Fully supported by `backend/db/schema.cpp`.

### 5. Security Architecture & Threat Model *(Rank #5)*
- **What it contains**: Detailed analysis of credential isolation (`.env` -> process env -> memory), PBKDF2-SHA256 600k + constant-time verification, SHA-256 session token hashing, SQLite parameterized queries, CORS, and `LIVE`-mode data integrity guards.
- **Why useful**: Useful for security reviews and viva defense.
- **Code support**: Fully supported by `crypto.cpp`, `angelone_live_connection.cpp`, `start-marketsim.ps1`, and `api.ts`.

### 6. Performance Benchmarks & Profiling Notes *(Rank #6)*
- **What it contains**: Throughput and latency measurements (e.g., SQLite `NORMAL` vs `FULL` sync commit timing from `hardening_tests.cpp`, PBKDF2 600k timing, matching engine and Monte Carlo runtime).
- **Why useful**: Quantifies system performance with empirical numbers.
- **Code support**: Partially supported (`hardening_tests.cpp` already prints SQLite sync & PBKDF2 timings); additional order-throughput/Monte Carlo benchmarks would require running targeted timing harnesses.

### 7. Academic Project Report Template & Mapping *(Rank #7)*
- **What it contains**: Chapter-by-chapter college report outline (Abstract, Literature Survey, SRS, Design, Implementation, Testing, Conclusion) mapped directly to the MarketSim documentation files.
- **Why useful**: Speeds up compiling a formal university submission.
- **Code support**: Fully supported by Parts A & B.

### 8. Troubleshooting & Operations Runbook *(Rank #8)*
- **What it contains**: Expanded diagnostics for Angel One error codes, OpenSSL/MinGW DLL issues, SQLite lock/migration recovery, and Vite proxy issues.
- **Why useful**: Practical debugging checklist for live demos.
- **Code support**: Supported by `market_handler.h` diagnostic reasons and `start-marketsim.ps1`.

---

*Let me know which of these (if any) you would like me to generate next.*
