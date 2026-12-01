// TESTS/acceptance_gap_tests.cpp
//
// Regression and acceptance tests for:
// 1. Stop order restoration across backend restart
// 2. Restored order execution, cancellation, and cash/quantity reservations
// 3. Failure injection during execution persistence (DB + in-memory consistency)

#include "../backend/services/app_state.h"
#include "../backend/db/database.h"
#include "../backend/db/schema.h"
#include "../backend/services/engine_restoration.h"
#include "../backend/services/order_service.h"
#include "../backend/vendor/sqlite/sqlite3.h"

#include <iostream>
#include <filesystem>
#include <cassert>
#include <string>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) \
    do { \
        if (cond) { \
            std::cout << "  PASS: " << msg << "\n"; \
            ++g_pass; \
        } else { \
            std::cerr << "  FAIL: " << msg << " (" << __FILE__ << ":" << __LINE__ << ")\n"; \
            ++g_fail; \
        } \
    } while (0)

namespace fs = std::filesystem;

static void cleanDb(const std::string& path) {
    std::error_code ec;
    fs::remove(path, ec);
    fs::remove(path + "-wal", ec);
    fs::remove(path + "-shm", ec);
}

// ---------------------------------------------------------------------------
// Test 1: Stop order restoration and cancellation across restart
// ---------------------------------------------------------------------------
void testStopOrderRestoration() {
    std::cout << "\n=== Test 1: Stop order restoration across restart ===\n";
    std::string dbPath = "data/test_stop_restoration.db";
    cleanDb(dbPath);

    execution::OrderId savedStopId = 0;
    std::string testSymbol = "NOVA";

    // Session 1: Place a pending BUY Stop order
    {
        marketsim::AppState app;
        app.initialize(dbPath);
        app.setupAccount("testuser", "test@example.com", "Password123!", 10000000); // 100k INR

        auto* broker = app.getBroker();
        auto* mkt = app.getMarket();
        CHECK(broker != nullptr, "Broker initialized");
        CHECK(mkt != nullptr && mkt->exists(testSymbol), "Market has test symbol");

        double currentPrice = mkt->getQuote(testSymbol).price();
        double triggerPrice = currentPrice * 1.10; // 10% above current price (valid BUY stop)

        auto receipt = broker->placeStopOrder(execution::OrderSide::Buy, testSymbol, 10, triggerPrice);
        savedStopId = receipt.order.id();
        CHECK(savedStopId > 0, "Stop order placed with positive ID");
        CHECK(receipt.order.isPending(), "Stop order is pending trigger");

        // Persist to database
        std::string orderIdStr = app.getOrderService().persistExecution(
            app.getDb(), app.getAccountId(), receipt,
            app.getLedgerService(), app.getInstrumentService());
        CHECK(!orderIdStr.empty(), "Stop order persisted to DB");

        // Verify order is in pendingStopOrders
        auto pending = app.getExecutionService()->pendingStopOrders();
        CHECK(!pending.empty(), "ExecutionService has pending stop order");
        CHECK(pending[0].id() == savedStopId, "Pending stop order ID matches");
    }

    // Session 2: Restart backend, verify restored stop order
    {
        marketsim::AppState app;
        app.initialize(dbPath); // Runs restorePortfolio and restoreOrders

        auto* exec = app.getExecutionService();
        CHECK(exec != nullptr, "ExecutionService restored");

        // Check pendingStopOrders
        auto pending = exec->pendingStopOrders();
        CHECK(!pending.empty(), "Pending stop order restored into engine");
        if (!pending.empty()) {
            CHECK(pending[0].id() == savedStopId, "Restored stop order preserves exact ID");
            CHECK(pending[0].symbol() == testSymbol, "Restored stop order symbol preserved");
            CHECK(pending[0].quantity() == 10, "Restored stop order quantity preserved");
            CHECK(pending[0].isPending(), "Restored stop order status is pending");
        }

        // Verify restored stop order can be cancelled via broker
        auto* broker = app.getBroker();
        bool cancelled = broker->cancelOrder(savedStopId);
        CHECK(cancelled, "Restored stop order can be cancelled via broker");

        // Update DB status to cancelled
        app.getOrderService().updateOrderStatus(app.getDb(), std::to_string(savedStopId), "CANCELLED", "User cancel");

        auto dbOrder = app.getOrderService().getOrder(app.getDb(), app.getAccountId(), std::to_string(savedStopId));
        CHECK(dbOrder.has_value(), "DB order found");
        if (dbOrder) {
            CHECK(dbOrder->status == "CANCELLED", "DB order status is CANCELLED");
        }
    }

    cleanDb(dbPath);
}

// ---------------------------------------------------------------------------
// Test 2: Limit order restoration, reservation, and execution
// ---------------------------------------------------------------------------
void testLimitOrderRestorationAndExecution() {
    std::cout << "\n=== Test 2: Limit order restoration, reservation & execution ===\n";
    std::string dbPath = "data/test_limit_restoration.db";
    cleanDb(dbPath);

    execution::OrderId savedLimitId = 0;
    std::string testSymbol = "QBIT";

    // Session 1: Place a BUY Limit order below market price (resting)
    {
        marketsim::AppState app;
        app.initialize(dbPath);
        app.setupAccount("testuser2", "test2@example.com", "Password123!", 50000000); // 500k INR

        auto* broker = app.getBroker();
        auto* mkt = app.getMarket();
        double currentPrice = mkt->getQuote(testSymbol).price();
        double limitPrice = currentPrice * 0.80; // 20% below market (will rest in book)

        auto receipt = broker->placeLimitOrder(execution::OrderSide::Buy, testSymbol, 5, limitPrice);
        savedLimitId = receipt.order.id();
        CHECK(savedLimitId > 0, "Limit order placed");
        CHECK(receipt.order.status() == execution::OrderStatus::New, "Limit order status is resting");

        app.getOrderService().persistExecution(
            app.getDb(), app.getAccountId(), receipt,
            app.getLedgerService(), app.getInstrumentService());

        double reserved = app.getExecutionService()->reservedCash();
        CHECK(reserved > 0.0, "Cash reserved for resting BUY limit order");
    }

    // Session 2: Restart backend, verify limit order restoration and cash reservation
    {
        marketsim::AppState app;
        app.initialize(dbPath);

        auto* exec = app.getExecutionService();
        CHECK(exec != nullptr, "Engine initialized");

        // Verify cash reservation reconstructed
        double reserved = exec->reservedCash();
        CHECK(reserved > 0.0, "Cash reservation correctly restored for open limit order");

        // Verify openUserOrders has the order with exact ID
        auto openOrders = exec->openUserOrders();
        CHECK(!openOrders.empty(), "openUserOrders has restored limit order");
        bool found = false;
        for (const auto& o : openOrders) {
            if (o.id() == savedLimitId) {
                found = true;
                CHECK(o.symbol() == testSymbol, "Restored limit order symbol matches");
                CHECK(o.remainingQuantity() == 5, "Restored limit order remaining qty matches");
            }
        }
        CHECK(found, "Restored order found in openUserOrders with exact ID");

        // Verify order can be cancelled and cash is released
        auto* broker = app.getBroker();
        bool cancelled = broker->cancelOrder(savedLimitId);
        CHECK(cancelled, "Restored limit order cancelled via broker");

        double reservedAfterCancel = exec->reservedCash();
        CHECK(reservedAfterCancel == 0.0, "Cash reservation released after cancellation");
    }

    cleanDb(dbPath);
}

// ---------------------------------------------------------------------------
// Test 3: Failure injection during persistence
// ---------------------------------------------------------------------------
void testFailureInjectionDuringPersistence() {
    std::cout << "\n=== Test 3: Failure injection during persistence ===\n";
    std::string dbPath = "data/test_failure_injection.db";
    cleanDb(dbPath);

    marketsim::AppState app;
    app.initialize(dbPath);
    app.setupAccount("failuser", "fail@example.com", "Password123!", 10000000); // 100k INR

    double initialCash = app.getPortfolio()->cash();
    size_t initialPositions = app.getPortfolio()->positions().size();

    // Place an order in broker
    auto* broker = app.getBroker();
    auto receipt = broker->placeMarketOrder(execution::OrderSide::Buy, "SOLR", 5);
    CHECK(receipt.filledQuantity() == 5, "Market order executed in memory");

    // Count records before attempting failed persistence
    int ordersBefore = 0;
    int ledgerBefore = 0;
    {
        sqlite3_stmt* stmt = nullptr;
        sqlite3_prepare_v2(app.getDb().getHandle(), "SELECT COUNT(*) FROM orders", -1, &stmt, nullptr);
        if (sqlite3_step(stmt) == SQLITE_ROW) ordersBefore = sqlite3_column_int(stmt, 0);
        sqlite3_finalize(stmt);

        sqlite3_prepare_v2(app.getDb().getHandle(), "SELECT COUNT(*) FROM cash_ledger", -1, &stmt, nullptr);
        if (sqlite3_step(stmt) == SQLITE_ROW) ledgerBefore = sqlite3_column_int(stmt, 0);
        sqlite3_finalize(stmt);
    }

    // Inject a failure: insert a duplicate order_id beforehand
    {
        sqlite3_stmt* stmt = nullptr;
        std::string dupSql = "INSERT INTO orders (order_id, account_id, symbol, side, order_type, status, requested_qty, remaining_qty, submitted_at, updated_at) "
                             "VALUES (?, ?, 'SOLR', 'BUY', 'MARKET', 'ACCEPTED', 5, 5, 1000, 1000);";
        sqlite3_prepare_v2(app.getDb().getHandle(), dupSql.c_str(), -1, &stmt, nullptr);
        std::string ordIdStr = std::to_string(receipt.order.id());
        sqlite3_bind_text(stmt, 1, ordIdStr.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_int64(stmt, 2, app.getAccountId());
        sqlite3_step(stmt);
        sqlite3_finalize(stmt);
    }

    // Now call persistExecution: it MUST throw because the order_id already exists (UNIQUE constraint violation)
    bool threwException = false;
    try {
        app.getOrderService().persistExecution(
            app.getDb(), app.getAccountId(), receipt,
            app.getLedgerService(), app.getInstrumentService());
    } catch (const std::exception& ex) {
        threwException = true;
        std::cout << "  Caught expected persistence failure: " << ex.what() << "\n";

        // Reconcile in-memory portfolio with durable DB state (same as in orders_handler.h)
        app.reloadPortfolio();
    }
    CHECK(threwException, "persistExecution threw exception on injected failure");

    // Verify DB financial state: cash_ledger has zero new entries from the failed operation
    int ledgerAfter = 0;
    {
        sqlite3_stmt* stmt = nullptr;
        sqlite3_prepare_v2(app.getDb().getHandle(), "SELECT COUNT(*) FROM cash_ledger", -1, &stmt, nullptr);
        if (sqlite3_step(stmt) == SQLITE_ROW) ledgerAfter = sqlite3_column_int(stmt, 0);
        sqlite3_finalize(stmt);
    }
    CHECK(ledgerAfter == ledgerBefore, "Cash ledger has no phantom entries after failure");

    // Verify in-memory financial state reconciled with database
    CHECK(app.getPortfolio()->cash() == initialCash, "In-memory portfolio cash reconciled to initial cash");
    CHECK(app.getPortfolio()->positions().size() == initialPositions, "In-memory positions reconciled to initial positions");

    cleanDb(dbPath);
}

int main() {
    std::cout << "==========================================================\n";
    std::cout << "  MarketSim Backend Acceptance Gap Tests\n";
    std::cout << "==========================================================\n";

    testStopOrderRestoration();
    testLimitOrderRestorationAndExecution();
    testFailureInjectionDuringPersistence();

    std::cout << "\n==========================================================\n";
    std::cout << "  Results: " << g_pass << " passed, " << g_fail << " failed\n";
    std::cout << "==========================================================\n";

    return (g_fail == 0) ? 0 : 1;
}
