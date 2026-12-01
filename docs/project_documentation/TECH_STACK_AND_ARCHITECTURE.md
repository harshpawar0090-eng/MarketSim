# MarketSim — Technology Stack and System Architecture

## PART 1: Complete Technology Stack

All versions below are verified directly from project build files (`cmakelists.txt`, `backend/CMakeLists.txt`, `frontend/package.json`, `backend/vendor/sqlite/sqlite3.h` / test output).

### 1. Programming Languages
| Technology | Version / Standard | Where Used | Why Selected & Role |
|---|---|---|---|
| **C++** | C++17 (`CMAKE_CXX_STANDARD 17`) | Core engine (`market/`, `execution/`, `portfolio/`, `risk/`, `analytics/`, `simulation/`, `backtest/`), Backend (`backend/`) | Deterministic memory control, low-latency order matching, binary packet parsing, RAII database transactions |
| **C** | C11/C99 | Vendored `sqlite3.c` | Official SQLite amalgamation compilation |
| **TypeScript** | `^5.5.4` | `frontend/src/` | Static type safety across API contracts, financial models, and React state |
| **JavaScript / JSX (ESM)** | ES2020+ | `frontend/vite.config.ts`, `eslint.config.js` | Frontend tooling configuration |
| **SQL** | SQLite SQL | `backend/db/schema.cpp`, `backend/services/*.cpp` | Relational schema, atomic transactions, ledger & fill queries |
| **PowerShell** | Windows PowerShell | `start-marketsim.ps1` | Safe `.env` loading into process environment without echoing secrets |

### 2. Backend Frameworks & Libraries
| Technology | Type | Where Used | Why Selected & Role |
|---|---|---|---|
| **cpp-httplib** (`vendor/httplib/httplib.h`) | Direct (vendored single-header) | `backend/server_main.cpp`, `backend/api/v1/*.h`, `angelone_live_connection.cpp` | Zero-external-install HTTP/1.1 REST + WebSocket server and TLS client (`CPPHTTPLIB_SSL_ENABLED`) |
| **OpenSSL** (`libssl`, `libcrypto`) | Direct (toolchain dependency) | `angelone_live_connection.cpp` | TLS/HTTPS & `wss://` transport for Angel One SmartAPI |
| **Windows BCrypt API** (`bcrypt`) | Direct (OS system library) | `backend/auth/crypto.cpp`, `angelone_live_connection.cpp` | PBKDF2-SHA256 password hashing, `BCryptGenRandom`, SHA-256 token hashing, HMAC-SHA1 for TOTP |
| **WinHTTP & IP Helper API** (`winhttp`, `iphlpapi`, `ws2_32`) | Direct (OS system libraries) | `angelone_live_connection.cpp` | SmartStream WebSocket client on Windows, runtime adapter MAC address lookup, socket support |
| **Qt 6 Widgets** (`Qt6 >= 6.2`, optional) | Direct (optional desktop GUI) | `GUI/*.cpp`, `GUI/*.h` | Legacy desktop GUI target (`marketsim_gui`), skipped automatically if Qt6 is not installed |

### 3. Frontend Frameworks & Libraries (`frontend/package.json`)
| Technology | Version | Type | Where Used | Role |
|---|---|---|---|---|
| **React** & **React DOM** | `^18.3.1` | Direct | `frontend/src/` | Component-based SPA UI |
| **React Router DOM** | `^6.26.2` | Direct | `App.tsx`, `ProtectedRoute.tsx`, `Sidebar.tsx` | Client-side routing across 11 authenticated routes + `/login`, `/setup` |
| **Tailwind CSS** | `^3.4.11` | Direct (dev/build) | `tailwind.config.ts`, `index.css`, all TSX | Utility-first styling |
| **Radix UI Primitives** | `^1.1.0`–`^2.1.1` | Direct | `components/ui/*`, `Topbar.tsx` | Accessible dialogs, tabs, dropdowns, selects, switches, tooltips |
| **Lucide React** | `^0.446.0` | Direct | Pages & components | Financial and UI iconography |
| **Apache ECharts** + `echarts-for-react` | `^5.5.1` / `^3.0.2` | Direct | `PortfolioChart.tsx`, `EfficientFrontierChart.tsx`, `CorrelationHeatmap.tsx`, `ScenarioComparison.tsx`, `ContributionChart.tsx` | Interactive charts, fan charts, scatter frontiers, heatmaps |
| **Lightweight Charts** | `^4.2.0` | Direct | `CandlestickChart.tsx` | Financial OHLC candlestick visualization |
| **date-fns** | `^3.6.0` | Direct | Chart/date formatting | Date manipulation |
| **clsx**, **tailwind-merge**, **class-variance-authority** | `^2.1.1` / `^2.5.2` / `^0.7.0` | Direct | `lib/utils.ts`, `components/ui/*` | Conditional class merging and component variants |

### 4. Database
- **SQLite** `3.54.1` (vendored amalgamation at `backend/vendor/sqlite/`): Embedded ACID relational engine compiled with `SQLITE_THREADSAFE=1`, `SQLITE_ENABLE_COLUMN_METADATA`, `SQLITE_ENABLE_FTS5`, `SQLITE_ENABLE_RTREE`. Configured at runtime with `PRAGMA journal_mode=WAL`, `PRAGMA synchronous=FULL`, `PRAGMA foreign_keys=ON`.

### 5. Build Systems & Development/Testing Tools
- **CMake** (`>= 3.16`): Multi-target C++ build (`marketsim_core`, `sqlite3`, `marketsim_db`, `marketsim_services`, `marketsim_backend`, `marketsim`, optional `marketsim_gui`, and 9 test executables).
- **MinGW-w64 GCC** (`libgcc_s_seh-1.dll`, `libstdc++-6.dll`, `libwinpthread-1.dll` copied to `build/backend/`).
- **Vite** (`^5.4.5`) + `@vitejs/plugin-react` (`^4.3.1`): Dev server and production bundler.
- **ESLint** (`^9.10.0`) + `@typescript-eslint/*` (`^8.5.0`) + `eslint-plugin-react-hooks` (`^7.1.1`): Static code quality checks.
- **Custom C++ Test Harnesses** (`TESTS/*.cpp`): Deterministic unit, integration, hardening, database, and live-localhost HTTP API test suites.

---

## PART 2: System Architecture

### End-to-End Live Data & Execution Architecture

```mermaid
flowchart LR
    AO["Angel One SmartAPI\n(REST Auth + wss:// SmartStream)"] --> ALC["AngelOneLiveConnection\n(WinHTTP/OpenSSL + Binary Parser)"]
    ALC --> AOP["AngelOneSmartAPIProvider\n(Token->Symbol Resolution)"]
    AOP --> QP["QuotePipeline\n(Validation, Drift & Staleness)"]
    QP --> MKT["market::Market & MarketIndex\n(In-Memory Quote State)"]
    QP --> EXEC["execution::ExecutionService\n(Stop Triggers & Book Liquidity)"]
    QP --> WSB["WebSocketBroadcaster\n(/ws/quotes JSON Stream)"]
    API["C++ REST Handlers\n(/api/v1/* via cpp-httplib)"] <--> APP["AppState\n(Mutex-Guarded Runtime)"]
    APP <--> DB["SQLite 3.54.1\n(WAL + FULL Sync)"]
    WSB --> REACT["React 18 Frontend\n(TradingContext + Pages)"]
    REACT <--> API
```

### Layer Responsibilities & Communication
1. **External Market Data Layer (`backend/market_data/`)**:
   - `AngelOneLiveConnection` authenticates over HTTPS, opens `wss://smartapisocket.angelone.in/smart-stream`, subscribes to 23 stocks + 5 indices (`NIFTY 50`, `NIFTY BANK`, `NIFTY IT`, `NIFTY MIDCAP 100`, `SENSEX`), and decodes 51-byte LTP / 123-byte Quote binary frames.
   - `QuotePipeline` validates prices/volumes, rejects out-of-window timestamps (`maxTimeDriftSec = 15`), flags stale feeds (`staleThresholdSec = 60`), updates `Market` / `MarketIndex` / `ExecutionService`, and notifies `WebSocketBroadcaster`.
2. **Core Domain Engine (`marketsim_core`)**:
   - Pure C++17 classes (`Market`, `Portfolio`, `RiskManager`, `MatchingEngine`, `OrderBook`, `ExecutionService`, `Broker`, `PortfolioIntelligence`, `SimulationEngine`, `BacktestEngine`) with zero HTTP or SQLite dependencies.
3. **Persistence & Services Layer (`marketsim_db`, `marketsim_services`)**:
   - `AppState` owns the runtime mutex, `Database`, domain services (`AuthService`, `AccountService`, `LedgerService`, `OrderService`, `PortfolioService`, `InstrumentService`, `EngineRestoration`), and core engine instances.
   - Every trade execution is committed atomically in a single SQLite `Transaction` (`orders` + `fills` + `cash_ledger` + `positions`).
4. **REST & WebSocket API Layer (`backend/api/v1/`, `server_main.cpp`)**:
   - Exposes `/api/v1/auth/*`, `/api/v1/account`, `/api/v1/portfolio/*`, `/api/v1/orders/*`, `/api/v1/trades`, `/api/v1/market/*`, `/api/v1/analytics/*`, and `/ws/quotes`.
5. **Presentation Layer (`frontend/src/`)**:
   - `AuthContext` manages Bearer tokens; `TradingContext` connects to `/ws/quotes` and polls status/portfolio; `api.ts` enforces strict `LIVE` mode guards (never substituting mock prices or mock OHLC bars when `data_mode === "LIVE"`).

### Key Sub-Flows

```mermaid
flowchart TD
    subgraph Auth ["Authentication Flow"]
        A1["React LoginPage/SetupPage"] -->|POST /api/v1/auth/login| A2["auth_handler.h"]
        A2 --> A3["AuthService::login()"]
        A3 --> A4["PBKDF2-SHA256 verifyPassword()"]
        A4 --> A5["SHA-256(token) stored in sessions"]
    end

    subgraph PaperOrder ["Paper Trading Order Flow"]
        O1["OrderTicket.tsx"] -->|POST /api/v1/orders| O2["orders_handler.h"]
        O2 --> O3["Broker -> ExecutionService -> RiskManager"]
        O3 --> O4["MatchingEngine -> OrderBook"]
        O4 --> O5["OrderService::persistExecution()\n(Single SQLite Transaction)"]
    end

    subgraph AnalyticsFlow ["Analytics & Scenario Flow"]
        AN1["AnalyticsPage / ScenarioLabPage"] -->|GET/POST /api/v1/analytics/*| AN2["analytics_handler.h"]
        AN2 --> AN3["Read-Only PortfolioIntelligence\nor Cloned Holdings"]
        AN3 --> AN4["JSON Metrics / Frontier / MC Paths"]
    end
```
