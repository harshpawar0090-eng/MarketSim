# MarketSim — Troubleshooting & Operations Runbook

Practical diagnostic and recovery guide for building, configuring, and operating MarketSim on Windows. **Never print or commit `.env` credential values when debugging.**

---

## 1. Prerequisites & Environment Setup

- **Expected Toolchain**: Windows 10/11, CMake ≥ 3.16, C++17 compiler (MinGW-w64 GCC or MSVC), Node.js + npm, PowerShell.
- **Verify Tools**:
  ```powershell
  cmake --version
  g++ --version
  node --version
  npm --version
  ```

---

## 2. Build, CMake & Dependency Issues

### 2.1 CMake / Compilation Errors
- **Symptom**: `cmake --build build --target marketsim_backend` fails with missing target, C++17 errors, or Qt6 warnings.
- **Possible Causes**: Stale `build/` cache, Qt6 not installed while `MARKETSIM_BUILD_GUI=ON`, or missing Windows system libraries (`bcrypt`, `winhttp`, `iphlpapi`, `ws2_32`).
- **Diagnostic & Corrective Actions**:
  1. Reconfigure cleanly from repo root (`cmakelists.txt`):
     ```powershell
     cmake -B build -DMARKETSIM_BUILD_GUI=OFF
     cmake --build build --target marketsim_backend -j 4
     ```
  2. To build and verify test targets as well:
     ```powershell
     cmake --build build --target market_data_tests http_api_tests hardening_tests -j 4
     ```
- **Relevant Files**: `cmakelists.txt`, `backend/CMakeLists.txt`

### 2.2 MinGW Runtime DLL Errors on Launch
- **Symptom**: `marketsim_backend.exe` exits immediately with `libstdc++-6.dll` or `libgcc_s_seh-64.dll` not found.
- **Corrective Action**: Ensure your MinGW `bin/` directory is on `PATH` in the PowerShell session before running `.\start-marketsim.ps1`.

### 2.3 npm & Vite Errors
- **Symptom**: `npm run dev` or `npm run build` fails in `frontend/` with missing modules or TypeScript errors.
- **Diagnostic & Corrective Actions**:
  ```powershell
  cd frontend
  npm install
  npm run lint
  npm run build
  ```
- **Relevant Files**: `frontend/package.json`, `frontend/vite.config.ts`

---

## 3. Backend Startup, Port Conflicts & Database Issues

### 3.1 Backend Binary Not Found / Port `8080` Already in Use
- **Symptom**: `start-marketsim.ps1` reports `Backend binary not found` or `ERROR: failed to bind 127.0.0.1:8080`.
- **Diagnostic Steps**:
  ```powershell
  Get-NetTCPConnection -LocalPort 8080 -ErrorAction SilentlyContinue
  ```
- **Corrective Actions**:
  - Build `marketsim_backend` first (`cmake --build build --target marketsim_backend`).
  - Stop any existing `marketsim_backend.exe` process, or override the port:
    ```powershell
    $env:MARKETSIM_PORT = "8081"
    .\start-marketsim.ps1
    ```
    *(If changing port, also update `frontend/vite.config.ts` proxy target from `http://localhost:8080`.)*
- **Relevant Files**: `start-marketsim.ps1`, `backend/server_main.cpp`, `frontend/vite.config.ts`

### 3.2 Database Initialization, Locks & Persistence
- **Symptom**: `Initialization error` on startup, `database is locked`, or missing tables.
- **Possible Causes**: Another process holds an exclusive SQLite lock, corrupted `-wal`/`-shm` sidecar files after hard crash, or unreadable parent directory.
- **Diagnostic & Corrective Actions**:
  1. Ensure only one `marketsim_backend.exe` instance is running against the DB file.
  2. Check startup stdout for `Database connected:` and `schema version 3`.
  3. Run DB smoke tests to validate SQLite & migrations:
     ```powershell
     .\build\backend\db_smoke_tests.exe
     ```
- **Relevant Files**: `backend/db/database.cpp`, `backend/db/schema.cpp`, `backend/services/app_state.cpp`

---

## 4. Application Authentication Failures

### 4.1 `401 Unauthorized` on API Calls
- **Symptom**: Protected endpoints return `Missing or invalid Authorization header` or `Invalid or expired session token`.
- **Possible Causes**: Token expired, user logged out (`revoked = 1`), or DB migrated from v2 to v3 (which intentionally drops legacy raw-token sessions).
- **Corrective Actions**:
  1. Check `GET /api/v1/auth/setup-status`.
  2. Re-authenticate via `POST /api/v1/auth/login` (or the frontend Login screen).
- **Relevant Files**: `backend/auth/session_middleware.h`, `backend/auth/auth_service.cpp`, `backend/api/v1/auth_handler.h`

### 4.2 `409 Conflict` on `/api/v1/auth/setup`
- **Symptom**: Setup fails with `Application user already exists`.
- **Cause**: MarketSim enforces a single-user schema (`CHECK(id = 1)`). Use `/api/v1/auth/login` instead.

---

## 5. Angel One Live Feed, TOTP, WebSocket & Quote Diagnostics

### 5.1 Credentials Not Loaded / Running in `SYNTHETIC` Mode
- **Symptom**: `GET /api/v1/market/live-status` shows `"credentials_configured": false` or `start-marketsim.ps1` prints `Notice: .env file not found. Running in SYNTHETIC market data mode.`
- **Corrective Action**: Place `.env` in the repository root with `ANGELONE_API_KEY`, `ANGELONE_CLIENT_CODE`, `ANGELONE_PIN`, and `ANGELONE_TOTP_SECRET`, then restart via `.\start-marketsim.ps1`. **Do not echo or log these values.**
- **Relevant Files**: `start-marketsim.ps1`, `backend/market_data/angelone_live_connection.cpp`

### 5.2 Angel One Authentication & TOTP Errors
- **Symptom**: `live_connected: false`, `provider_status: "Failed"` or `"Disconnected"` even though `credentials_configured: true`.
- **Possible Causes**: Incorrect `ANGELONE_TOTP_SECRET` (must be valid Base32 secret), system clock skew > 30s breaking RFC 6238 TOTP, invalid MPIN/API key, or network/WinHTTP failure.
- **Diagnostic & Corrective Actions**:
  1. Sync Windows system time (`w32tm /resync` or Windows Time settings).
  2. Verify `.env` keys have no trailing spaces or accidental formatting.
  3. Inspect `GET /api/v1/market/live-status` for `provider_status` and `diagnostic_reason`.
- **Relevant Files**: `backend/market_data/angelone_live_connection.cpp`, `backend/market_data/angel_one_provider.cpp`

### 5.3 WebSocket Disconnections & Missing Live Quotes
- **Symptom**: `live_connected: true` or `Reconnecting`, but `ltp` is `0.00` and `has_live_quote: false`.
- **Diagnostic Steps**:
  Query `GET /api/v1/market/live-status` and `GET /api/v1/market/session`:
  - Check `session_state`: if `CLOSED`, `HOLIDAY`, or `PRE_OPEN`, no continuous ticks are emitted by NSE/BSE.
  - Check `pipeline_total_accepted`, `pipeline_total_rejected`, `pipeline_total_stale`: if `rejected` climbs, inspect packet parsing/validation.
  - Check `subscribed_symbols_count`, `subscribed_stocks_count`, `subscribed_indices_count`, `resolved_subscriptions_count`.
- **Relevant Files**: `backend/api/v1/market_handler.h`, `backend/market_data/quote_pipeline.cpp`, `backend/market_data/websocket_broadcaster.cpp`

### 5.4 Subscription & Instrument Mapping Problems
- **Symptom**: Specific symbol or index has `has_live_quote: false` while others update.
- **Possible Causes**: Symbol missing from `nse_instruments` or wrong `exchange` / `exchange_token` (e.g., `SENSEX` requires `BSE` exchange type `3`, token `99919000`; NSE indices use exchange type `1`).
- **Corrective Action**: Verify `nse_instruments` seed list in `backend/db/schema.cpp` and test dynamic subscription via `POST /api/v1/market/live/subscribe`.
- **Relevant Files**: `backend/db/schema.cpp`, `backend/market_data/nse_instrument_service.cpp`

### 5.5 Market Closure & Holiday Calendar Behavior
- **Symptom**: `session_state` is `"HOLIDAY"` or `"CLOSED"`, or future-year holiday checks behave conservatively.
- **Explanation**: `MarketSessionManager` (`backend/market_data/market_session.cpp`) enforces IST regular hours (`09:15–15:30 IST`), pre-open (`09:00–09:15 IST`), and the explicitly configured 2026 NSE Capital Market holiday calendar (16 weekday holidays including Jan 15, 2026 per NSE/CMTR/72260). Unconfigured years return `isHolidayCalendarConfigured(year) == false`.
- **Verification**:
  ```powershell
  .\build\backend\market_data_tests.exe
  ```
- **Relevant Files**: `backend/market_data/market_session.cpp`, `TESTS/market_data_tests.cpp`

---

## 6. REST API & Frontend/Backend Communication Issues

### 6.1 Frontend Cannot Reach Backend (`/api/*` 502 / Network Error)
- **Symptom**: React UI shows disconnected state or Vite proxy `ECONNREFUSED 127.0.0.1:8080`.
- **Corrective Actions**:
  1. Confirm backend health directly:
     ```powershell
     Invoke-RestMethod http://127.0.0.1:8080/api/v1/health
     ```
  2. Start `marketsim_backend` via `.\start-marketsim.ps1` before or alongside `npm run dev` in `frontend/`.
  3. Confirm `frontend/vite.config.ts` proxies `/api` to `http://localhost:8080`.

### 6.2 `400 invalid_mode` on `POST /api/v1/market/tick`
- **Symptom**: Tick endpoint returns `Synthetic tick generation is disabled in LIVE market data mode`.
- **Explanation**: Expected guard in `backend/api/v1/market_handler.h`. Switch mode to `SYNTHETIC` via `POST /api/v1/market/mode` if testing simulated ticks.

### 6.3 Backtesting Page Shows Unavailable Notice
- **Symptom**: `BacktestingPage.tsx` reports backend backtesting unavailable.
- **Explanation**: Known architectural boundary — `/api/v1/backtest` is not wired in `backend/server_main.cpp`.

### 6.4 Full Verification Health Check Command Sequence
```powershell
.\build\backend\market_data_tests.exe
.\build\backend\http_api_tests.exe
.\build\backend\hardening_tests.exe
.\build\backend\db_smoke_tests.exe
```
