# MarketSim — UML & Sequence Diagrams

All diagrams in this document are derived directly from the MarketSim C++ backend, `marketsim_core` library, SQLite schema, and React/TypeScript frontend.

---

## 1. System Component Architecture

```mermaid
flowchart LR
    User["User Browser\nReact 19 + TypeScript + Vite"]
    WSClient["Browser WebSocket\n/ws/quotes"]

    subgraph Backend["MarketSim C++ Backend (marketsim_backend)"]
        HTTP["cpp-httplib Server\n127.0.0.1:8080"]
        AuthMW["session_middleware.h\nBearer Token Check"]
        Handlers["REST Handlers\nauth, account, portfolio,\norders, trades, market, analytics"]
        AppState["AppState\n(Mutex-Protected Coordinator)"]
        Services["Domain Services\nAuth, Account, Ledger,\nOrder, Portfolio, Instrument"]
        Core["marketsim_core\nMarket, Portfolio, Broker,\nExecutionService, MatchingEngine,\nRiskManager, PortfolioIntelligence"]
        Pipeline["QuotePipeline +\nMarketSessionManager +\nWebSocketBroadcaster"]
        Angel["AngelOneSmartAPIProvider\n+ AngelOneLiveConnection"]
        DB["SQLite 3.54.1\n(WAL + FULL sync)"]
    end

    AngelCloud["Angel One SmartAPI\nREST Login + SmartStream WSS"]

    User -->|"HTTP /api/v1/*"| HTTP
    WSClient <-->|"JSON Ticks / Ping"| HTTP
    HTTP --> AuthMW --> Handlers --> AppState
    AppState --> Services --> DB
    AppState --> Core
    AppState --> Pipeline
    HTTP -->|"Broadcast"| Pipeline
    Angel -->|"NormalizedQuote"| Pipeline
    Angel <-->|"WinHTTP + WebSocket"| AngelCloud
```

---

## 2. Backend Class Diagram

```mermaid
classDiagram
    class AppState {
        -mutex mtx_
        -Database db_
        -MarketDataMode dataMode_
        -unique_ptr~Market~ market_
        -unique_ptr~Portfolio~ portfolio_
        -unique_ptr~ExecutionService~ executionService_
        -unique_ptr~Broker~ broker_
        -unique_ptr~PortfolioIntelligence~ portfolioIntel_
        -unique_ptr~AngelOneSmartAPIProvider~ angelOneProvider_
        +initialize(dbPath)
        +setupAccount(...)
        +reloadPortfolio()
    }

    class Database {
        -sqlite3* db_
        +open(config)
        +execute(sql)
        +close()
    }

    class Transaction {
        -Database* db_
        -bool active_
        -bool committed_
        +commit()
        +rollback()
    }

    class MarketDataProvider {
        <<abstract>>
        +providerName()* string
        +connect()* bool
        +disconnect()* void
        +subscribe(symbols)* void
        #emitQuote(q)
    }

    class AngelOneSmartAPIProvider {
        +connect() bool
        +subscribe(symbols) void
        +isLiveConnectionActive() bool
        +getSubscriptionStats() SubscriptionStats
    }

    class Broker {
        -ExecutionService& service_
        +placeMarketOrder(...) OrderReceipt
        +placeLimitOrder(...) OrderReceipt
        +placeStopOrder(...) OrderReceipt
        +cancelOrder(id) bool
    }

    class Scenario {
        <<abstract>>
        +apply(realMarket)* map
    }
    class BullScenario
    class BearScenario
    class CustomScenario

    AppState *-- Database
    AppState *-- Broker
    AppState *-- AngelOneSmartAPIProvider
    Transaction ..> Database : guards
    MarketDataProvider <|-- AngelOneSmartAPIProvider
    Scenario <|-- BullScenario
    Scenario <|-- BearScenario
    Scenario <|-- CustomScenario
```

---

## 3. Frontend Component Architecture

```mermaid
flowchart TD
    Main["main.tsx"] --> App["App.tsx (BrowserRouter)"]
    App --> AuthCtx["AuthProvider / TradingProvider\n(TradingContext.tsx)"]
    AuthCtx --> Layout["AppLayout (Sidebar + Topbar)"]
    Layout --> Pages["Pages"]
    Pages --> Dash["DashboardPage"]
    Pages --> Mkt["MarketsPage"]
    Pages --> Watch["WatchlistsPage"]
    Pages --> Trade["TradePage"]
    Pages --> Port["PortfolioPage"]
    Pages --> Ord["OrdersPage"]
    Pages --> Ana["AnalyticsPage"]
    Pages --> Scen["ScenarioLabPage"]
    Pages --> Back["BacktestingPage (Unavailable Notice)"]
    Pages --> Set["SettingsPage"]

    AuthCtx --> Api["services/api.ts\n(REST Fetch + Bearer Token)"]
    AuthCtx --> WS["WebSocket Client\n(/ws/quotes)"]
```

---

## 4. Application Authentication Sequence

```mermaid
sequenceDiagram
    actor User
    participant FE as React Frontend
    participant API as auth_handler.h
    participant Auth as AuthService + crypto.cpp
    participant DB as SQLite (app_user, sessions)

    User->>FE: Submit username + password
    FE->>API: POST /api/v1/auth/login
    API->>Auth: login(db, username, password)
    Auth->>DB: SELECT id, password_hash FROM app_user
    DB-->>Auth: storedHash
    Auth->>Auth: verifyPassword() [PBKDF2-SHA256 600k]
    alt Invalid credentials
        Auth-->>API: std::nullopt
        API-->>FE: 401 Unauthorized
    else Valid credentials
        Auth->>Auth: generateSessionToken() [BCryptGenRandom 32B]
        Auth->>Auth: sha256Hex(rawToken)
        Auth->>DB: INSERT INTO sessions(token_hash, user_id, expires_at)
        Auth-->>API: Session(rawToken, expiresAt)
        API-->>FE: 200 OK {token, expires_at, user}
    end
```

---

## 5. Angel One SmartAPI Authentication Sequence

```mermaid
sequenceDiagram
    participant App as AppState::initialize()
    participant Prov as AngelOneSmartAPIProvider
    participant Conn as AngelOneLiveConnection
    participant Env as Process Environment (.env)
    participant AO as Angel One SmartAPI

    App->>Prov: connect()
    Prov->>Env: Read API Key, Client Code, MPIN, TOTP Secret
    alt Missing credentials
        Prov-->>App: Disconnected (SYNTHETIC fallback)
    else Credentials present
        Prov->>Conn: authenticate()
        Conn->>Conn: Generate 6-digit RFC 6238 TOTP
        Conn->>AO: POST /rest/auth/angelbroking/user/v1/loginByPassword (WinHTTP)
        AO-->>Conn: jwtToken + feedToken
        Conn->>AO: WSS Connect (SmartStream v2)
        Conn->>AO: Send subscription JSON (mode, exchangeType 1=NSE / 3=BSE, tokens)
    end
```

---

## 6. Live Market Data Pipeline Sequence

```mermaid
sequenceDiagram
    participant AO as Angel One SmartStream WSS
    participant Conn as AngelOneLiveConnection
    participant Pipe as QuotePipeline
    participant Mkt as market::Market / Index Registry
    participant WSB as WebSocketBroadcaster
    participant FE as React Frontend

    AO->>Conn: Binary v2 tick packet (paise, token, exchangeType)
    Conn->>Conn: Parse binary header & payload (paise / 100.0 -> INR)
    Conn->>Pipe: ingest(NormalizedQuote)
    Pipe->>Pipe: Validate finiteness, bounds, freshness
    alt Invalid packet
        Pipe->>Pipe: totalRejectedInvalid++
    else Valid packet
        Pipe->>Pipe: totalAccepted++, totalIngested++
        alt isIndex == true
            Pipe->>Mkt: Store in liveIndexQuotes_
        else Equity stock
            Pipe->>Mkt: Update Market::Quote (LTP, bid/ask, volume)
        end
        Pipe->>WSB: broadcastQuote(NormalizedQuote)
        WSB->>FE: WS Text Frame {"type":"quote", ...}
    end
```

---

## 7. Paper-Trading Order Execution Sequence

```mermaid
sequenceDiagram
    actor User
    participant FE as TradePage
    participant OrdH as orders_handler.h
    participant Auth as requireAuth
    participant Brk as Broker -> ExecutionService -> MatchingEngine
    participant OrdSvc as OrderService
    participant DB as SQLite (WAL + FULL)

    User->>FE: Place Order (symbol, side, type, qty)
    FE->>OrdH: POST /api/v1/orders (Bearer + idempotency_key)
    OrdH->>Auth: Validate token_hash in sessions
    OrdH->>OrdH: Lock app.getMutex()
    OrdH->>OrdSvc: idempotencyKeyExists(key)?
    OrdH->>Brk: placeMarketOrder / placeLimitOrder / ...
    alt Rejected by RiskManager or OrderBook
        Brk-->>OrdH: throw OrderRejectedError
        OrdH-->>FE: 400 {"error":"order_rejected"}
    else Accepted / Filled
        Brk-->>OrdH: OrderReceipt (order + fills)
        OrdH->>OrdSvc: persistExecution(...)
        OrdSvc->>DB: BEGIN IMMEDIATE (db::Transaction)
        OrdSvc->>DB: INSERT orders, fills, cash_ledger, UPSERT positions
        OrdSvc->>DB: COMMIT
        OrdH-->>FE: 201 Created {order_id, order_status, filled_qty, avg_fill_price_inr}
    end
```

---

## 8. Portfolio Update & Valuation Flow

```mermaid
flowchart LR
    Fill["Order Fill / Live Quote Tick"] --> Port["In-Memory Portfolio\n(cash, positions, avgEntryPrice)"]
    Fill --> DB["SQLite\n(positions, cash_ledger)"]
    Port --> Summary["GET /api/v1/portfolio/summary"]
    Mkt["In-Memory Market\n(Current LTP)"] --> Summary
    Summary --> Calc["Invested = SUM(qty * avgCost)\nMarketVal = SUM(qty * LTP)\nUnrealised = MarketVal - Invested\nEquity = Cash + Reserved + MarketVal"]
```

---

## 9. Analytics & Simulation Execution Sequence

```mermaid
sequenceDiagram
    actor User
    participant FE as AnalyticsPage / ScenarioLabPage
    participant AnaH as analytics_handler.h
    participant Core as PortfolioIntelligence / SimulationEngine

    User->>FE: Request Risk Metrics / What-If / Monte Carlo / Frontier
    FE->>AnaH: GET or POST /api/v1/analytics/*
    AnaH->>AnaH: requireAuth + lock(app.getMutex())
    AnaH->>Core: Compute metrics on const Portfolio & Market
    Core-->>AnaH: Result DTO (Sharpe, VaR, FanChart, FrontierPoints)
    AnaH-->>FE: 200 OK JSON
```

---

## 10. Database Interaction & Transaction Lifecycle

```mermaid
sequenceDiagram
    participant Svc as OrderService / AuthService
    participant Txn as db::Transaction
    participant DB as sqlite3* (FULLMUTEX, WAL, FULL)

    Svc->>Txn: Transaction txn(db)
    Txn->>DB: BEGIN IMMEDIATE
    Svc->>DB: Prepared Statement (sqlite3_prepare_v2 + bind)
    alt Exception thrown before commit()
        Svc-->>Txn: Stack unwinding -> ~Transaction()
        Txn->>DB: ROLLBACK
    else Success
        Svc->>Txn: txn.commit()
        Txn->>DB: COMMIT (fsync with synchronous=FULL)
    end
```
