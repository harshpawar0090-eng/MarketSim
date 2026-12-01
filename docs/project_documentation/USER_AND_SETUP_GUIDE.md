# MarketSim — User and Setup Guide

## 1. System Requirements & Required Software
- **OS**: Windows 10 / 11 (x64) — backend links Windows system libraries (`bcrypt`, `ws2_32`, `winhttp`, `iphlpapi`).
- **C++ Toolchain**: CMake `>= 3.16`, MinGW-w64 GCC (C++17) with OpenSSL (`libssl`, `libcrypto`) for Angel One HTTPS/WSS.
- **Node.js**: Node.js 18+ and `npm` for the React/Vite frontend.
- *(Optional)* **Qt 6 (`>= 6.2` Widgets)** if building the legacy `marketsim_gui` desktop target.

---

## 2. Understanding the Three Mode Concepts

| Term | Meaning in MarketSim |
|---|---|
| **PAPER TRADING** | **Trading Mode** (always active). Orders execute inside the local C++ `MatchingEngine` against virtual INR capital. **Zero real orders are ever sent to Angel One.** |
| **LIVE** | **Market Data Mode**. Angel One SmartAPI credentials are configured; real NSE/BSE equity and index prices stream via SmartStream WebSocket 2.0. |
| **SIMULATED** | **Market Data Mode**. Angel One credentials are not configured (or backend is in synthetic mode); the C++ `Market` advances prices synthetically for offline practice. |

Topbar displays 5 granular feed states: `SIMULATED`, `DISCONNECTED`, `LIVE — CONNECTED`, `LIVE — AWAITING MARKET DATA` (e.g., outside `09:15–15:30 IST` or on NSE holidays/weekends), and `LIVE — RECEIVING QUOTES`.

---

## 3. Initial Build & Setup

### Step 1: Build the C++ Backend
```powershell
cmake -B build -G "MinGW Makefiles"
cmake --build build --target marketsim_backend -j 4
```

### Step 2: Install Frontend Dependencies
```powershell
npm --prefix frontend install
```

### Step 3: Configure Angel One Live Data (Optional)
For `SIMULATED` mode, skip this step. For `LIVE` mode, copy `.env.example` to `.env` in the repository root and replace the placeholders:
```ini
ANGELONE_API_KEY=YOUR_ANGEL_ONE_API_KEY_HERE
ANGELONE_CLIENT_CODE=YOUR_ANGEL_ONE_CLIENT_CODE_HERE
ANGELONE_PIN=YOUR_ANGEL_ONE_PIN_HERE
ANGELONE_TOTP_SECRET=YOUR_ANGEL_ONE_BASE32_TOTP_SECRET_HERE
MARKETSIM_HOST=127.0.0.1
MARKETSIM_PORT=8080
```
> **Security Note**: `ANGELONE_TOTP_SECRET` is the **Base32 seed** from your Angel One 2FA setup—not the rotating 6-digit code. Never commit `.env` or share credentials.

---

## 4. Running MarketSim

### Start the Backend
```powershell
.\start-marketsim.ps1
```
This script loads `.env` into the process environment (without printing secret values), initializes `data/marketsim.db`, applies SQLite migrations, connects to Angel One if configured, and listens on `http://127.0.0.1:8080`.

### Start the Frontend
In a second terminal:
```powershell
npm --prefix frontend run dev
```
Open the Vite URL printed in the terminal (default `http://localhost:5173`).

---

## 5. Using the Application
1. **First-Launch Setup (`/setup`)**: Enter username, email, password, and starting virtual capital (INR). This initializes `app_user`, `account`, and your `INITIAL_DEPOSIT` ledger entry.
2. **Login (`/login`)**: Sign in with your username and password.
3. **Dashboard (`/dashboard`)**: View the Topbar feed state, 5-index strip (`NIFTY 50`, `SENSEX`, `NIFTY BANK`, `NIFTY IT`, `NIFTY MIDCAP 100` + `MarketSim 50` simulated benchmark), portfolio cards, equity curve, market breadth, gainers/losers, and recent trades.
4. **Markets & Stock Detail (`/markets`, `/stocks/:symbol`)**: Search/sort NSE instruments, star symbols to watchlists, or open a stock detail page. *(In `LIVE` mode, the historical OHLC candlestick chart shows an unavailable notice because no historical bar feed is wired.)*
5. **Placing Paper Trades (`/trade`)**: Choose an instrument, select `BUY` or `SELL`, `MARKET` or `LIMIT` (plus quantity/limit price), and submit.
6. **Orders & Portfolio (`/orders`, `/portfolio`)**: Monitor open/filled/cancelled orders, cancel open limit orders (releasing reserved cash/shares), and inspect holdings, average cost, invested amount, and P&L.
7. **Analytics (`/analytics`)**: View Sharpe, Sortino, Volatility, VaR/CVaR, Max Drawdown (available after $\ge 10$ portfolio snapshots), Efficient Frontier optimization, and concentration warnings.
8. **Scenario Lab (`/scenario-lab`)**: Run isolated What-If trades, sector/symbol Stress Tests, target-weight Rebalancing, and Geometric Brownian Motion Monte Carlo simulations without altering real holdings.
9. **Backtesting (`/backtesting`)**: Displays strategy configuration (`SMA Crossover`, `RSI Mean Reversion`, `Buy & Hold`). Calling `Run` against `marketsim_backend` currently shows `BacktestUnavailableNotice` because `/api/v1/backtest` is not registered in `server_main.cpp`.

---

## 6. Troubleshooting Common Errors
- **`Backend binary not found` in `start-marketsim.ps1`**: Run `cmake --build build --target marketsim_backend` first.
- **Topbar shows `SIMULATED` even with `.env` present**: Verify all four `ANGELONE_*` keys are non-empty in `.env` and you launched via `.\start-marketsim.ps1` (not by double-clicking the `.exe` directly without env vars).
- **Topbar shows `LIVE — AWAITING MARKET DATA`**: Normal outside NSE equity hours (`09:15–15:30 IST`, Mon–Fri) or on NSE holidays (e.g. weekends or the 16 configured 2026 holidays).
- **Risk metrics show "Insufficient snapshot history"**: Place trades or let snapshots accumulate until `snapshot_count >= 10`.
