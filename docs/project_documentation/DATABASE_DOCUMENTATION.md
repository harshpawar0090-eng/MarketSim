# MarketSim — Database Documentation

## 1. Database Architecture & SQLite Configuration

MarketSim uses **SQLite 3.54.1** (vendored amalgamation at `backend/vendor/sqlite/`) as an embedded ACID relational database.
- **Default File Path**: `data/marketsim.db` resolved relative to the project root (`backend/db/db_config.cpp`), overridable via `MARKETSIM_DB_PATH` or `MARKETSIM_DATA_DIR`.
- **Monetary Precision**: All monetary amounts are stored as **`INTEGER` paise** ($1\text{ INR} = 100\text{ paise}$) to prevent IEEE-754 floating-point rounding drift in ledgers and averages.
- **Timestamps**: Stored as **`INTEGER` Unix epoch seconds (UTC)**.
- **Runtime PRAGMAs** (`backend/db/database.cpp`):
  - `PRAGMA journal_mode = WAL;` (Write-Ahead Logging for concurrent reads + crash resilience)
  - `PRAGMA synchronous = FULL;` (durable fsync on commit, verified in `hardening_tests.cpp` T16)
  - `PRAGMA foreign_keys = ON;` (strict referential integrity)
  - `PRAGMA busy_timeout = 5000;`
- **RAII Transactions** (`backend/db/transaction.h`, `transaction.cpp`): `db::Transaction` issues `BEGIN IMMEDIATE` on construction and automatically executes `ROLLBACK` in its destructor if `commit()` was not called.

---

## 2. Entity-Relationship Diagram (Generated from `backend/db/schema.cpp`)

```mermaid
erDiagram
    app_user {
        INTEGER id PK "CHECK(id = 1)"
        TEXT username UK
        TEXT email UK
        TEXT password_hash "PBKDF2-SHA256 600k"
        INTEGER created_at
        INTEGER is_active
    }

    sessions {
        TEXT token_hash PK "SHA-256 of raw token"
        INTEGER user_id FK
        INTEGER created_at
        INTEGER expires_at
        INTEGER revoked
    }

    account {
        INTEGER id PK "CHECK(id = 1)"
        INTEGER user_id FK
        TEXT display_name
        TEXT currency "INR"
        INTEGER initial_capital_paise
        INTEGER created_at
        INTEGER updated_at
    }

    cash_ledger {
        INTEGER id PK
        INTEGER account_id FK
        TEXT entry_type "INITIAL_DEPOSIT/BUY/SELL/..."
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
        TEXT exchange "NSE/BSE"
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
        TEXT side "BUY/SELL"
        TEXT order_type "MARKET/LIMIT/STOP/STOP_LIMIT"
        TEXT status
        INTEGER requested_qty
        INTEGER filled_qty
        INTEGER remaining_qty
        INTEGER limit_price_paise
        INTEGER trigger_price_paise
        INTEGER avg_fill_price_paise
        INTEGER total_charges_paise
        TEXT idempotency_key UK
        INTEGER engine_order_id UK
        INTEGER submitted_at
        INTEGER updated_at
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
        TEXT name PK "order_id / fill_id"
        INTEGER next_val
    }

    app_user ||--o{ sessions : "authenticates"
    app_user ||--|| account : "owns"
    account ||--o{ cash_ledger : "records"
    account ||--o{ positions : "holds"
    account ||--o{ orders : "places"
    account ||--o{ fills : "settles"
    account ||--o{ portfolio_snapshots : "tracks"
    instruments ||--o{ positions : "referenced by"
    instruments ||--o{ orders : "traded in"
    orders ||--o{ fills : "produces"
```

---

## 3. Schema Migrations (`v1 -> v2 -> v3`)

| Version | Migration Function | Summary of Changes |
|---|---|---|
| **v1 -> v2** | `Schema::migrate_v1_to_v2` | Creates core tables (`app_user`, `sessions`, `account`, `cash_ledger`, `instruments`, `positions`, `orders`, `fills`, `portfolio_snapshots`) and indexes inside one transaction. |
| **v2 -> v3** | `Schema::migrate_v2_to_v3` | Hardening migration: adds `id_sequences` (`order_id`, `fill_id`), ensures `orders.engine_order_id` + unique partial index, recreates `sessions` with `token_hash` PK (revoking raw-token sessions), and syncs sequences from existing data. |
| **Always** | `Schema::ensureNseInstrumentsTable` | Creates `nse_instruments`, indexes `(exchange, exchange_token)` and `(symbol)`, and upserts 20 NSE equities, 5 NSE/BSE indices (`NIFTY 50`, `NIFTY BANK`, `NIFTY IT`, `NIFTY MIDCAP 100`, `SENSEX`), and 3 simulation compatibility symbols (`NOVA`, `QBIT`, `SOLR`). |

---

## 4. Atomic Persistence & Restart Recovery

1. **Order & Fill Execution (`OrderService::persistExecution`)**:
   - Wraps order insert, all fill inserts, cash ledger debits/credits, and position updates in **one** `db::Transaction`.
   - Uses `IdGenerator::nextOrderId` / `nextFillId` backed by `id_sequences`.
   - Enforces `idempotency_key` uniqueness and plain `INSERT` (not `INSERT OR IGNORE`) so conflicts fail loudly and roll back.
2. **Portfolio Reconstruction on Restart (`PortfolioService::restorePortfolio`)**:
   - Reads `account.initial_capital_paise` to initialize `Portfolio(startingCashInr)`.
   - Queries every row from `fills` ordered chronologically (`ORDER BY filled_at ASC, id ASC`) and replays each through `portfolio.applyBuyFill()` / `portfolio.applySellFill()`.
3. **Open Order Restoration (`EngineRestoration::restoreOrders`)**:
   - Queries `orders` with active statuses (`ACCEPTED`, `PENDING`, `PARTIAL`) and re-submits resting `LIMIT` and `STOP` / `STOP_LIMIT` orders into `ExecutionService` while preserving their `engine_order_id` and cash/share reservations.
