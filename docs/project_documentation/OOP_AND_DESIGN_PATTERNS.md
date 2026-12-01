# MarketSim — Object-Oriented Programming (OOP) & Design Patterns

This document catalogs the C++17 Object-Oriented Programming principles and software design patterns **actually implemented** in the MarketSim codebase, with exact source file references and genuine code excerpts.

---

## 1. Core OOP Concepts in MarketSim

### 1.1 Encapsulation & Invariant Protection
- **Where**: `Simulation/Simulation.h`, `Broker/Broker.h`, `backend/services/app_state.h`, `backend/db/transaction.h`
- **Explanation**: Internal state (`db_`, `active_`, `committed_`, `service_`, `portfolio_`, `mtx_`) is kept `private`, exposed only through validated public methods. In `simulation::SimulationEngine`, encapsulation is paired with `const`-correctness so that hypothetical scenarios cannot mutate live `Portfolio` or `Market` state.
- **Code Example** (`simulation/simulation.h`):
```cpp
class SimulationEngine {
public:
    static SimulationResult run(const portfolio::Portfolio &realPortfolio,
                                const market::Market &realMarket,
                                const Scenario &scenario);
};
```

### 1.2 Abstraction & Interfaces (Pure Virtual Base Classes)
- **Where**: `backend/market_data/market_data_provider.h` (`MarketDataProvider`), `simulation/simulation.h` (`Scenario`), `backtest/strategy.h` (`Strategy`)
- **Explanation**: Abstract base classes define provider-independent or algorithm-independent contracts using pure virtual (`= 0`) functions and virtual destructors (`virtual ~ClassName() = default;`).
- **Code Example** (`backend/market_data/market_data_provider.h`):
```cpp
class MarketDataProvider {
public:
    virtual ~MarketDataProvider() = default;
    virtual std::string providerName() const = 0;
    virtual bool connect() = 0;
    virtual void disconnect() = 0;
    virtual bool isConnected() const = 0;
    virtual ProviderStatus getStatus() const = 0;
    virtual void subscribe(const std::vector<std::string>& symbols) = 0;
    virtual void unsubscribe(const std::vector<std::string>& symbols) = 0;
    virtual std::vector<std::string> getSubscriptions() const = 0;
};
```

### 1.3 Inheritance & Runtime Polymorphism
- **Where**:
  - `simulation::Scenario` → `BullScenario`, `BearScenario`, `CustomScenario` (`simulation/simulation.h`)
  - `backtest::Strategy` → `BuyAndHoldStrategy`, `MovingAverageCrossStrategy` (`backtest/strategy.h`)
  - `market_data::MarketDataProvider` → `AngelOneSmartAPIProvider` (`backend/market_data/angel_one_provider.h`)
- **Explanation**: Concrete subclasses override pure virtual methods with `override` to provide distinct runtime behavior through a uniform base reference or pointer.
- **Code Example** (`backtest/strategy.h`):
```cpp
class Strategy {
public:
    virtual ~Strategy() = default;
    virtual std::string name() const = 0;
    virtual std::vector<OrderIntent> onStep(const MarketView &view) = 0;
};

class BuyAndHoldStrategy : public Strategy {
public:
    BuyAndHoldStrategy(std::string symbol, int quantity);
    std::string name() const override;
    std::vector<OrderIntent> onStep(const MarketView &view) override;
private:
    std::string symbol_;
    int quantity_;
};
```

### 1.4 Composition & Ownership
- **Where**: `backend/services/app_state.h` (`AppState`), `broker/broker.h` (`Broker`)
- **Explanation**: `AppState` composes domain services (`AuthService`, `AccountService`, `LedgerService`, `OrderService`, `PortfolioService`, `InstrumentService`), market-data components (`MarketSessionManager`, `QuotePipeline`, `WebSocketBroadcaster`, `AngelOneSmartAPIProvider`), and engine components (`Market`, `MarketIndex`, `Portfolio`, `ExecutionService`, `Broker`, `PortfolioIntelligence`) rather than using deep inheritance.

### 1.5 Constructors, Destructors, Move Semantics & Non-Copyable Guards
- **Where**: `backend/db/database.h` & `database.cpp` (`Database`), `backend/db/transaction.h` (`Transaction`), `backend/services/app_state.h` (`AppState`)
- **Explanation**: Resource-owning classes delete copy constructors and copy assignment (`= delete`) to prevent double-free or shared-handle corruption, while `Database` and `Transaction` implement noexcept move constructors and move assignment operators.
- **Code Example** (`backend/db/database.cpp`):
```cpp
Database::Database(Database&& other) noexcept
    : db_(other.db_)
    , config_(std::move(other.config_))
    , resolved_path_(std::move(other.resolved_path_)) {
    other.db_ = nullptr;
}

Database::~Database() {
    close();
}
```

### 1.6 RAII (Resource Acquisition Is Initialization)
- **Where**: `backend/db/transaction.h` (`db::Transaction`), `backend/db/database.h` (`db::Database`), `std::lock_guard<std::mutex>` across `backend/api/v1/*.h`
- **Explanation**: `db::Transaction` acquires a SQLite `IMMEDIATE` transaction on construction and automatically calls `ROLLBACK` in `~Transaction()` if `commit()` was not invoked. Similarly, `std::lock_guard<std::mutex>` guarantees mutex release on every return or exception path.

### 1.7 Smart Pointers
- **Where**: `backend/services/app_state.h`
- **Explanation**: `AppState` manages heap-allocated subsystems via `std::unique_ptr` (`angelOneProvider_`, `market_`, `marketIndex_`, `portfolio_`, `executionService_`, `broker_`, `portfolioIntel_`), ensuring deterministic cleanup in `~AppState()`.

### 1.8 Templates & Generic Programming
- **Where**: `std::optional<T>`, `std::vector<T>`, `std::map<K,V>`, `std::unordered_map<K,V>`, `std::unique_ptr<T>`, `std::lock_guard<Mutex>`, `std::function<Sig>` used throughout `marketsim_core` and `backend`.
- *(Note: MarketSim relies on C++17 STL class/function templates rather than custom user-defined template metaprogramming hierarchies.)*

---

## 2. SOLID Principles in MarketSim

| Principle | How MarketSim Applies It | Concrete Example |
|---|---|---|
| **S — Single Responsibility** | Separates HTTP routing (`api/v1/*`), persistence (`services/*`, `db/*`), matching (`MatchingEngine`), risk (`RiskManager`), and quote normalization (`QuotePipeline`). | `Broker` handles client-facing entry only; `OrderService` handles SQL persistence. |
| **O — Open/Closed** | New what-if scenarios, backtest strategies, or market-data feeds can be added by subclassing `Scenario`, `Strategy`, or `MarketDataProvider` without editing `SimulationEngine` or `BacktestEngine`. | `BullScenario`, `BearScenario`, `CustomScenario` extend `Scenario`. |
| **L — Liskov Substitution** | Any `Scenario` subclass can be passed to `SimulationEngine::run(...)`; any `Strategy` subclass works with `BacktestEngine`. | `SimulationEngine::run(portfolio, market, scenario)` |
| **I — Interface Segregation** | `backtest::MarketView` exposes only read-only `market()`, `portfolio()`, `stepIndex()`, and bounded `history()` to `Strategy`, preventing look-ahead bias and direct mutation. | `backtest/strategy.h` (`MarketView`) |
| **D — Dependency Inversion** | High-level pipelines depend on `MarketDataProvider` and `QuoteCallback` / `StatusCallback` abstractions rather than hardcoding vendor sockets inside `Market`. | `backend/market_data/market_data_provider.h` |

---

## 3. Identifiable Design Patterns

| Pattern | Participant(s) | Source File | Implementation Details |
|---|---|---|---|
| **Facade** | `broker::Broker`, `marketsim::AppState` | `broker/broker.h`, `backend/services/app_state.h` | `Broker` exposes a clean trading API over `ExecutionService`, `MatchingEngine`, `OrderBook`, and `RiskManager`. `AppState` unifies DB, auth, services, engine, and market data for HTTP handlers. |
| **Strategy** | `simulation::Scenario`, `backtest::Strategy` | `simulation/simulation.h`, `backtest/strategy.h` | Encapsulates interchangeable algorithms (`BullScenario`/`BearScenario`/`CustomScenario`; `BuyAndHoldStrategy`/`MovingAverageCrossStrategy`) behind virtual interfaces. |
| **Observer / Callback** | `MarketDataProvider`, `QuotePipeline`, `WebSocketBroadcaster` | `market_data_provider.h`, `quote_pipeline.h`, `websocket_broadcaster.h` | `MarketDataProvider` emits ticks via `QuoteCallback` (`std::function<void(const NormalizedQuote&)>`); `QuotePipeline` ingests and fans out updates to `Market` and `WebSocketBroadcaster`. |
| **RAII Guard** | `db::Transaction`, `db::Database` | `backend/db/transaction.h`, `backend/db/database.h` | Ties SQLite transaction rollback/commit and handle closure to C++ object lifetimes. |
| **Repository / Service Layer** | `OrderService`, `LedgerService`, `PortfolioService`, `AccountService`, `InstrumentService` | `backend/services/*.h` | Isolates SQLite prepared-statement queries and domain persistence from HTTP handlers. |
| **Value Object / DTO** | `NormalizedQuote`, `SimulationResult`, `OrderReceipt`, `MarketDepth` | `market_data_provider.h`, `simulation.h`, `broker.h` | Immutable/self-contained snapshots returned across module boundaries without exposing internal mutable handles. |
| **Idempotency Key Guard** | `OrderService::idempotencyKeyExists` | `backend/api/v1/orders_handler.h` | Prevents duplicate order execution on client retries using `orders.idempotency_key` (`UNIQUE` index). |
