# MarketSim — Database Data Dictionary & Persistence Architecture

This document provides the complete schema dictionary and persistence architecture for MarketSim's embedded SQLite 3.54.1 database (`backend/vendor/sqlite/`), verified directly against `backend/db/schema.cpp`, `backend/db/database.cpp`, `backend/db/transaction.cpp`, and `backend/db/id_generator.cpp`.

---

## 1. Storage Conventions & Engine Configuration

| Setting / Convention | Value / Implementation | Source |
|---|---|---|
| **SQLite Engine** | SQLite 3.54.1 (vendored amalgamation) | `backend/vendor/sqlite/` |
| **Open Flags** | `SQLITE_OPEN_READWRITE \| SQLITE_OPEN_CREATE \| SQLITE_OPEN_FULLMUTEX` | `backend/db/database.cpp` |
| **Journal Mode** | `PRAGMA journal_mode = WAL;` (disk DBs) | `backend/db/database.cpp` |
| **Synchronous Mode** | `PRAGMA synchronous = FULL;` (full fsync on commit for financial durability) | `backend/db/database.cpp` |
| **Foreign Keys** | `PRAGMA foreign_keys = ON;` | `backend/db/database.cpp` |
| **Busy Timeout** | Configurable (`config_.busy_timeout_ms`) via `sqlite3_busy_timeout` | `backend/db/database.cpp` |
| **Monetary Units** | `INTEGER` **paise** (1 INR = 100 paise) — avoids floating-point rounding drift | `backend/db/schema.cpp` |
| **Timestamps** | `INTEGER` Unix epoch seconds (UTC) | `backend/db/schema.cpp` |
| **Schema Versioning** | `PRAGMA user_version` (currently version `3`) | `backend/db/schema.cpp` |

---

## 2. Entity-Relationship (ER) Diagram

```mermaid
erDiagram
    app_user ||--o{ sessions : "has"
    app_user ||--|| account : "owns (1:1)"
    account ||--o{ cash_ledger : "records"
    account ||--o{ positions : "holds"
    account ||--o{ orders : "places"
    account ||--o{ fills : "settles"
    account ||--o{ portfolio_snapshots : "tracks"
    instruments ||--o{ positions : "referenced_by"
    instruments ||--o{ orders : "referenced_by"
    orders ||--o{ fills : "generates"

    app_user {
        INTEGER id PK "CHECK(id = 1)"
        TEXT username UK
        TEXT email UK
        TEXT password_hash
        INTEGER created_at
        INTEGER is_active
    }
    sessions {
        TEXT token_hash PK "SHA-256 hex"
        INTEGER user_id FK
        INTEGER created_at
        INTEGER expires_at
        INTEGER revoked
    }
    account {
        INTEGER id PK "CHECK(id = 1)"
        INTEGER user_id FK
        TEXT display_name
        TEXT currency
        INTEGER initial_capital_paise
        INTEGER created_at
        INTEGER updated_at
    }
    cash_ledger {
        INTEGER id PK
        INTEGER account_id FK
        TEXT entry_type
        INTEGER amount_paise
        INTEGER balance_after_paise
        TEXT reference_id
        TEXT description
        INTEGER created_at
    }
    instruments {
        TEXT symbol PK
        TEXT display_name
        TEXT sector
        TEXT exchange
        INTEGER created_at
    }
    nse_instruments {
        TEXT symbol PK
        TEXT exchange
        TEXT exchange_token
        TEXT instrument_name
        INTEGER lot_size
        INTEGER tick_size_paise
        TEXT isin
        TEXT sector
        INTEGER is_active
        INTEGER created_at
        INTEGER updated_at
    }
    positions {
        INTEGER id PK
        INTEGER account_id FK
        TEXT symbol FK
        INTEGER quantity
        INTEGER avg_price_paise
        INTEGER is_short
        INTEGER realised_pnl_paise
        INTEGER created_at
        INTEGER updated_at
    }
    orders {
        TEXT order_id PK
        INTEGER account_id FK
        TEXT symbol FK
        TEXT side
        TEXT order_type
        TEXT status
        INTEGER requested_qty
        INTEGER filled_qty
        INTEGER remaining_qty
        INTEGER limit_price_paise
        INTEGER trigger_price_paise
        INTEGER avg_fill_price_paise
        INTEGER total_charges_paise
        TEXT rejection_reason
        TEXT cancellation_reason
        INTEGER submitted_at
        INTEGER accepted_at
        INTEGER filled_at
        INTEGER cancelled_at
        INTEGER updated_at
        TEXT idempotency_key UK
        INTEGER engine_order_id
    }
    fills {
        INTEGER id PK
        INTEGER fill_id UK
        TEXT order_id FK
        INTEGER account_id FK
        TEXT symbol
        TEXT side
        INTEGER quantity
        INTEGER price_paise
        INTEGER charges_paise
        INTEGER filled_at
    }
    portfolio_snapshots {
        INTEGER id PK
        INTEGER account_id FK
        INTEGER snapshot_at
        INTEGER cash_paise
        INTEGER portfolio_value_paise
        INTEGER total_equity_paise
        INTEGER realised_pnl_paise
        INTEGER unrealised_pnl_paise
    }
    id_sequences {
        TEXT name PK
        INTEGER next_val
    }
```

---

## 3. Table-by-Table Data Dictionary

### 3.1 `app_user`
Single-user application account enforced at the schema level via `CHECK(id = 1)`.

| Column | Type | Null | Default | Constraints / Notes |
|---|---|---|---|---|
| `id` | `INTEGER` | NO | — | `PRIMARY KEY CHECK(id = 1)` |
| `username` | `TEXT` | NO | — | `UNIQUE` |
| `email` | `TEXT` | YES | `NULL` | `UNIQUE` |
| `password_hash` | `TEXT` | NO | — | PBKDF2-SHA256 hash (`pbkdf2-sha256$<iter>$<salt>$<hash>`) |
| `created_at` | `INTEGER` | NO | — | UTC epoch seconds |
| `is_active` | `INTEGER` | NO | `1` | Boolean flag (`1` = active) |

### 3.2 `sessions` (v3 Schema)
Stores SHA-256 hashes of bearer session tokens. Raw tokens are never stored in the database.

| Column | Type | Null | Default | Constraints / Notes |
|---|---|---|---|---|
| `token_hash` | `TEXT` | NO | — | `PRIMARY KEY` (64-char SHA-256 hex) |
| `user_id` | `INTEGER` | NO | — | `REFERENCES app_user(id) ON DELETE CASCADE` |
| `created_at` | `INTEGER` | NO | — | UTC epoch seconds |
| `expires_at` | `INTEGER` | NO | — | UTC epoch seconds |
| `revoked` | `INTEGER` | NO | `0` | `1` if logged out / invalidated |

- **Indexes**: `idx_sessions_user_id(user_id)`, `idx_sessions_expires_at(expires_at)`

### 3.3 `account`
Virtual paper-trading account (`CHECK(id = 1)`).

| Column | Type | Null | Default | Constraints / Notes |
|---|---|---|---|---|
| `id` | `INTEGER` | NO | — | `PRIMARY KEY CHECK(id = 1)` |
| `user_id` | `INTEGER` | NO | — | `REFERENCES app_user(id) ON DELETE CASCADE` |
| `display_name` | `TEXT` | NO | `'My Portfolio'` | Display label |
| `currency` | `TEXT` | NO | `'INR'` | Account currency |
| `initial_capital_paise` | `INTEGER` | NO | — | Starting virtual capital in paise |
| `created_at` | `INTEGER` | NO | — | UTC epoch seconds |
| `updated_at` | `INTEGER` | NO | — | UTC epoch seconds |

### 3.4 `cash_ledger`
Append-only financial audit log. Every cash movement (`INITIAL_DEPOSIT`, `BUY`, `SELL`, `CHARGE`, `RESERVE`, `RELEASE`, `DEPOSIT`, `WITHDRAWAL`, `ADJUSTMENT`) appends a row.

| Column | Type | Null | Default | Constraints / Notes |
|---|---|---|---|---|
| `id` | `INTEGER` | NO | — | `PRIMARY KEY AUTOINCREMENT` |
| `account_id` | `INTEGER` | NO | — | `REFERENCES account(id) ON DELETE CASCADE` |
| `entry_type` | `TEXT` | NO | — | Ledger event category |
| `amount_paise` | `INTEGER` | NO | — | Signed: positive = credit, negative = debit |
| `balance_after_paise` | `INTEGER` | NO | — | Running cash balance after entry |
| `reference_id` | `TEXT` | YES | `NULL` | Order ID or setup reference |
| `description` | `TEXT` | NO | — | Human-readable note |
| `created_at` | `INTEGER` | NO | — | UTC epoch seconds |

- **Index**: `idx_ledger_account(account_id, created_at)`

### 3.5 `instruments`
Known tradable stock symbols referenced by `positions` and `orders`.

| Column | Type | Null | Default | Constraints / Notes |
|---|---|---|---|---|
| `symbol` | `TEXT` | NO | — | `PRIMARY KEY` |
| `display_name` | `TEXT` | YES | `NULL` | Company name |
| `sector` | `TEXT` | YES | `NULL` | Sector label |
| `exchange` | `TEXT` | NO | `'NSE'` | Exchange code |
| `created_at` | `INTEGER` | NO | — | UTC epoch seconds |

### 3.6 `nse_instruments`
Official Angel One SmartAPI instrument master mapping (20 NSE bluechips, 5 genuine NSE/BSE indices, and 3 simulation compatibility symbols seeded by `Schema::ensureNseInstrumentsTable`).

| Column | Type | Null | Default | Constraints / Notes |
|---|---|---|---|---|
| `symbol` | `TEXT` | NO | — | `PRIMARY KEY` |
| `exchange` | `TEXT` | NO | `'NSE'` | `'NSE'` or `'BSE'` (for `SENSEX`) |
| `exchange_token` | `TEXT` | NO | — | Angel One numeric token (e.g., `"2885"`, `"99926000"`) |
| `instrument_name` | `TEXT` | YES | `NULL` | Official name |
| `lot_size` | `INTEGER` | NO | `1` | Trading lot size |
| `tick_size_paise` | `INTEGER` | NO | `5` | Minimum price increment (5 paise = ₹0.05) |
| `isin` | `TEXT` | YES | `NULL` | ISIN identifier |
| `sector` | `TEXT` | YES | `NULL` | Sector or `"Index"` |
| `is_active` | `INTEGER` | NO | `1` | Active flag |
| `created_at` | `INTEGER` | NO | — | UTC epoch seconds |
| `updated_at` | `INTEGER` | NO | — | UTC epoch seconds |

- **Indexes**: `UNIQUE idx_nse_instruments_token(exchange, exchange_token)`, `idx_nse_instruments_symbol(symbol)`

### 3.7 `positions`
Current net holdings per `(account_id, symbol, is_short)`.

| Column | Type | Null | Default | Constraints / Notes |
|---|---|---|---|---|
| `id` | `INTEGER` | NO | — | `PRIMARY KEY AUTOINCREMENT` |
| `account_id` | `INTEGER` | NO | — | `REFERENCES account(id) ON DELETE CASCADE` |
| `symbol` | `TEXT` | NO | — | `REFERENCES instruments(symbol)` |
| `quantity` | `INTEGER` | NO | `0` | Share count |
| `avg_price_paise` | `INTEGER` | NO | `0` | Weighted average entry price in paise |
| `is_short` | `INTEGER` | NO | `0` | `0` = long, `1` = short |
| `realised_pnl_paise` | `INTEGER` | NO | `0` | Cumulative realised P&L for this position |
| `created_at` | `INTEGER` | NO | — | UTC epoch seconds |
| `updated_at` | `INTEGER` | NO | — | UTC epoch seconds |

- **Constraints & Indexes**: `UNIQUE(account_id, symbol, is_short)`, `idx_positions_account(account_id)`

### 3.8 `orders`
Full paper-trading order lifecycle.

| Column | Type | Null | Default | Constraints / Notes |
|---|---|---|---|---|
| `order_id` | `TEXT` | NO | — | `PRIMARY KEY` (DB-generated sequence ID as string) |
| `account_id` | `INTEGER` | NO | — | `REFERENCES account(id) ON DELETE CASCADE` |
| `symbol` | `TEXT` | NO | — | `REFERENCES instruments(symbol)` |
| `side` | `TEXT` | NO | — | `'BUY'` or `'SELL'` |
| `order_type` | `TEXT` | NO | — | `'MARKET'`, `'LIMIT'`, `'STOP'`, `'STOP_LOSS'`, `'TAKE_PROFIT'`, `'STOP_LIMIT'` |
| `status` | `TEXT` | NO | — | `'OPEN'`, `'PARTIALLY_FILLED'`, `'FILLED'`, `'CANCELLED'`, `'REJECTED'` |
| `requested_qty` | `INTEGER` | NO | — | Original order quantity |
| `filled_qty` | `INTEGER` | NO | `0` | Executed quantity |
| `remaining_qty` | `INTEGER` | NO | — | Unfilled quantity |
| `limit_price_paise` | `INTEGER` | YES | `NULL` | Limit price (paise) |
| `trigger_price_paise` | `INTEGER` | YES | `NULL` | Stop/trigger price (paise) |
| `avg_fill_price_paise` | `INTEGER` | YES | `NULL` | Volume-weighted average fill price |
| `total_charges_paise` | `INTEGER` | NO | `0` | Brokerage/charges |
| `rejection_reason` | `TEXT` | YES | `NULL` | Populated if rejected |
| `cancellation_reason` | `TEXT` | YES | `NULL` | Populated if cancelled |
| `submitted_at` | `INTEGER` | NO | — | UTC epoch seconds |
| `accepted_at` | `INTEGER` | YES | `NULL` | UTC epoch seconds |
| `filled_at` | `INTEGER` | YES | `NULL` | UTC epoch seconds |
| `cancelled_at` | `INTEGER` | YES | `NULL` | UTC epoch seconds |
| `updated_at` | `INTEGER` | NO | — | UTC epoch seconds |
| `idempotency_key` | `TEXT` | YES | `NULL` | `UNIQUE` client retry key |
| `engine_order_id` | `INTEGER` | YES | `NULL` | `MatchingEngine` internal ID (added in v3) |

- **Indexes**: `idx_orders_account(account_id, submitted_at)`, `idx_orders_status(account_id, status)`, `idx_orders_idem(idempotency_key)`, `UNIQUE idx_orders_engine_id(engine_order_id) WHERE engine_order_id IS NOT NULL`

### 3.9 `fills`
Individual execution fill records (one row per matched lot).

| Column | Type | Null | Default | Constraints / Notes |
|---|---|---|---|---|
| `id` | `INTEGER` | NO | — | `PRIMARY KEY AUTOINCREMENT` |
| `fill_id` | `INTEGER` | NO | — | `UNIQUE` (from `id_sequences`) |
| `order_id` | `TEXT` | NO | — | `REFERENCES orders(order_id)` |
| `account_id` | `INTEGER` | NO | — | `REFERENCES account(id) ON DELETE CASCADE` |
| `symbol` | `TEXT` | NO | — | Stock symbol |
| `side` | `TEXT` | NO | — | `'BUY'` or `'SELL'` |
| `quantity` | `INTEGER` | NO | — | Lot fill quantity |
| `price_paise` | `INTEGER` | NO | — | Execution price in paise |
| `charges_paise` | `INTEGER` | NO | `0` | Lot charges |
| `filled_at` | `INTEGER` | NO | — | UTC epoch seconds |

- **Indexes**: `idx_fills_order(order_id)`, `idx_fills_account(account_id, filled_at)`

### 3.10 `portfolio_snapshots`
Periodic equity snapshots for historical performance charts.

| Column | Type | Null | Default | Constraints / Notes |
|---|---|---|---|---|
| `id` | `INTEGER` | NO | — | `PRIMARY KEY AUTOINCREMENT` |
| `account_id` | `INTEGER` | NO | — | `REFERENCES account(id) ON DELETE CASCADE` |
| `snapshot_at` | `INTEGER` | NO | — | UTC epoch seconds |
| `cash_paise` | `INTEGER` | NO | — | Cash balance |
| `portfolio_value_paise` | `INTEGER` | NO | — | Holdings market value |
| `total_equity_paise` | `INTEGER` | NO | — | Total equity |
| `realised_pnl_paise` | `INTEGER` | NO | — | Cumulative realised P&L |
| `unrealised_pnl_paise` | `INTEGER` | NO | — | Unrealised P&L at snapshot |

- **Index**: `idx_snapshots_account(account_id, snapshot_at)`

### 3.11 `id_sequences` (v3 Schema)
Persistent monotonic sequence counters (`'order_id'`, `'fill_id'`) surviving server restarts.

| Column | Type | Null | Default | Constraints / Notes |
|---|---|---|---|---|
| `name` | `TEXT` | NO | — | `PRIMARY KEY` |
| `next_val` | `INTEGER` | NO | `1` | Next ID to allocate |

---

## 4. Migrations, Transactions, WAL Mode, and Recovery

1. **Migrations (`Schema::applyMigrations`)**:
   - Reads `PRAGMA user_version`.
   - `v1 -> v2`: Creates core tables (`app_user`, `sessions`, `account`, `cash_ledger`, `instruments`, `positions`, `orders`, `fills`, `portfolio_snapshots`) inside a single atomic `Transaction`.
   - `v2 -> v3`: Adds `id_sequences`, adds `engine_order_id` to `orders` if missing, drops legacy raw-token `sessions` table and recreates it with `token_hash` as `PRIMARY KEY`, and calls `IdGenerator::syncFromExisting(db)`.
   - Always calls `ensureNseInstrumentsTable(db)` using `INSERT ... ON CONFLICT(symbol) DO UPDATE` so instrument tokens stay current.
2. **RAII Transactions (`db::Transaction`)**:
   - Constructor executes `BEGIN IMMEDIATE;`, acquiring a write lock upfront to prevent SQLite write-upgrade deadlocks.
   - Destructor automatically executes `ROLLBACK;` if `commit()` was not called, guaranteeing exception safety.
3. **WAL & Recovery**:
   - With `PRAGMA journal_mode = WAL;` and `PRAGMA synchronous = FULL;`, committed order/fill/ledger/position writes are durable on disk.
   - On startup (`AppState::initialize()`), `EngineRestoration` reconstructs in-memory `Portfolio` cash, positions, and open resting orders from SQLite. If `POST /api/v1/orders` encounters a persistence exception after in-memory matching, `orders_handler.h` calls `app.reloadPortfolio()` to re-sync memory with SQLite.
