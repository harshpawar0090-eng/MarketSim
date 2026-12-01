// TESTS/phase2b_tests.cpp
//
// MarketSim Phase 2B persistent paper trading test suite.
// Tests:
// 1. Schema migrations and table existence (user_version = 2)
// 2. Crypto: BCrypt PBKDF2-SHA256 password hashing, verification, token generation
// 3. Auth service: single user constraint, login, logout, session expiration
// 4. Account service: initial capital, cash balance, reserved cash
// 5. Cash ledger: append-only accounting, balance after, integer paise accuracy
// 6. Order & trade persistence: order lifecycle, fills, positions
// 7. Short selling & covering persistence
// 8. Idempotency: duplicate order prevention
// 9. Order cancellation & status update
// 10. Restart restoration & data integrity (complete offline cycle)

#include "../backend/db/database.h"
#include "../backend/db/schema.h"
#include "../backend/auth/crypto.h"
#include "../backend/auth/auth_service.h"
#include "../backend/services/account_service.h"
#include "../backend/services/ledger_service.h"
#include "../backend/services/order_service.h"
#include "../backend/services/portfolio_service.h"
#include "../backend/services/instrument_service.h"
#include "../backend/services/app_state.h"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <string>

// Lightweight test framework
static int g_checks_run = 0;
static int g_checks_failed = 0;

#define CHECK(cond) do { \
    ++g_checks_run; \
    if (!(cond)) { \
        std::cerr << "FAILED: " #cond " at " __FILE__ ":" << __LINE__ << "\n"; \
        ++g_checks_failed; \
    } \
} while(0)

#define CHECK_EQUAL(a, b) do { \
    ++g_checks_run; \
    if ((a) != (b)) { \
        std::cerr << "FAILED: " #a " == " #b " (" << (a) << " != " << (b) << ") at " __FILE__ ":" << __LINE__ << "\n"; \
        ++g_checks_failed; \
    } \
} while(0)

// ---------------------------------------------------------------------------
// Test 1: Schema migrations & table existence
// ---------------------------------------------------------------------------
void test_schema_migrations() {
    std::cout << "[Test 1] Schema migrations and table existence...\n";
    marketsim::db::Database db;
    db.open(":memory:");

    marketsim::db::Schema::applyMigrations(db);

    CHECK(db.getUserVersion() >= 2);
    CHECK(db.tableExists("app_user"));
    CHECK(db.tableExists("sessions"));
    CHECK(db.tableExists("account"));
    CHECK(db.tableExists("cash_ledger"));
    CHECK(db.tableExists("instruments"));
    CHECK(db.tableExists("positions"));
    CHECK(db.tableExists("orders"));
    CHECK(db.tableExists("fills"));
    CHECK(db.tableExists("portfolio_snapshots"));
}

// ---------------------------------------------------------------------------
// Test 2: Crypto password hashing & session tokens
// ---------------------------------------------------------------------------
void test_crypto() {
    std::cout << "[Test 2] Password hashing, verification, session tokens...\n";
    std::string pass = "SecurePass123!";
    std::string hash = marketsim::auth::hashPassword(pass);

    CHECK(!hash.empty());
    CHECK(hash.find("pbkdf2-sha256$") != std::string::npos);
    CHECK(marketsim::auth::verifyPassword(pass, hash));
    CHECK(!marketsim::auth::verifyPassword("WrongPassword", hash));
    CHECK(!marketsim::auth::verifyPassword("", hash));

    std::string token1 = marketsim::auth::generateSessionToken();
    std::string token2 = marketsim::auth::generateSessionToken();
    CHECK_EQUAL(token1.length(), 64);
    CHECK_EQUAL(token2.length(), 64);
    CHECK(token1 != token2);
}

// ---------------------------------------------------------------------------
// Test 3: Auth service (single user, sessions)
// ---------------------------------------------------------------------------
void test_auth_service() {
    std::cout << "[Test 3] Auth service (single user, sessions)...\n";
    marketsim::db::Database db;
    db.open(":memory:");
    marketsim::db::Schema::applyMigrations(db);

    marketsim::auth::AuthService auth;
    CHECK(!auth.isSetupComplete(db));

    auto user = auth.createUser(db, "trader_alice", "alice@example.com", "mypassword123");
    CHECK_EQUAL(user.id, 1);
    CHECK_EQUAL(user.username, "trader_alice");
    CHECK(auth.isSetupComplete(db));

    // Second user creation must throw (single user application)
    bool threw = false;
    try {
        auth.createUser(db, "trader_bob", "bob@example.com", "mypassword123");
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);

    // Invalid login
    auto badLogin = auth.login(db, "trader_alice", "wrong_pass");
    CHECK(!badLogin.has_value());

    // Valid login
    auto session = auth.login(db, "trader_alice", "mypassword123");
    CHECK(session.has_value());
    CHECK_EQUAL(session->userId, 1);
    CHECK_EQUAL(session->token.length(), 64);

    // Validate session
    auto validUser = auth.validateSession(db, session->token);
    CHECK(validUser.has_value());
    CHECK_EQUAL(validUser->username, "trader_alice");

    // Logout
    bool loggedOut = auth.logout(db, session->token);
    CHECK(loggedOut);

    // Token should no longer be valid
    auto afterLogout = auth.validateSession(db, session->token);
    CHECK(!afterLogout.has_value());
}

// ---------------------------------------------------------------------------
// Test 4: Account & Cash Ledger
// ---------------------------------------------------------------------------
void test_account_and_ledger() {
    std::cout << "[Test 4] Account management and cash ledger...\n";
    marketsim::db::Database db;
    db.open(":memory:");
    marketsim::db::Schema::applyMigrations(db);

    marketsim::auth::AuthService auth;
    auto user = auth.createUser(db, "alice", "alice@example.com", "pass12345");

    marketsim::services::AccountService accSvc;
    int64_t initialCapital = 10000000; // 100,000.00 INR in paise
    auto acc = accSvc.createAccount(db, user.id, initialCapital, "Alice Portfolio");

    CHECK_EQUAL(acc.id, 1);
    CHECK_EQUAL(acc.initialCapitalPaise, initialCapital);
    CHECK_EQUAL(acc.currency, "INR");

    marketsim::services::LedgerService ledgerSvc;
    CHECK_EQUAL(ledgerSvc.computeBalance(db, acc.id), initialCapital);
    CHECK_EQUAL(accSvc.currentCashPaise(db, acc.id), initialCapital);

    // Debit cash (BUY 10 shares @ 2500.00 INR = 25,000.00 INR = 2,500,000 paise)
    int64_t buyAmount = 2500000;
    ledgerSvc.recordEntry(db, acc.id, "BUY", -buyAmount, "ORD-1", "BUY 10 RELIANCE");
    CHECK_EQUAL(ledgerSvc.computeBalance(db, acc.id), initialCapital - buyAmount);

    // Credit cash (SELL 5 shares @ 2600.00 INR = 13,000.00 INR = 1,300,000 paise)
    int64_t sellAmount = 1300000;
    ledgerSvc.recordEntry(db, acc.id, "SELL", sellAmount, "ORD-2", "SELL 5 RELIANCE");
    CHECK_EQUAL(ledgerSvc.computeBalance(db, acc.id), initialCapital - buyAmount + sellAmount);

    // Verify history
    auto history = ledgerSvc.getHistory(db, acc.id);
    CHECK_EQUAL(history.size(), 3); // INITIAL_DEPOSIT, BUY, SELL
}

// ---------------------------------------------------------------------------
// Test 5: Order, Fills, and Position Persistence
// ---------------------------------------------------------------------------
void test_order_and_fill_persistence() {
    std::cout << "[Test 5] Order, fills, and position persistence...\n";
    marketsim::AppState app;
    app.initialize(":memory:");

    app.setupAccount("bob", "bob@example.com", "secret1234", 10000000); // 100k INR
    auto* broker = app.getBroker();
    CHECK(broker != nullptr);

    // Place a market buy order for a stock known to exist in seeded market
    // Seeded market has stocks like "RELIANCE", "TCS", "INFY", etc.
    std::string testSymbol = app.getMarket()->allStocks().begin()->first;

    auto receipt = broker->placeMarketOrder(execution::OrderSide::Buy, testSymbol, 10);
    CHECK_EQUAL(receipt.filledQuantity(), 10);

    // Persist order and fills
    app.getOrderService().persistOrder(app.getDb(), app.getAccountId(), receipt, "idemp-001");
    app.getOrderService().persistFills(app.getDb(), app.getAccountId(), receipt,
                                       app.getLedgerService(), app.getInstrumentService());

    // Verify orders table
    auto orders = app.getOrderService().getOrders(app.getDb(), app.getAccountId());
    CHECK_EQUAL(orders.size(), 1);
    CHECK_EQUAL(orders[0].symbol, testSymbol);
    CHECK_EQUAL(orders[0].status, "FILLED");
    CHECK_EQUAL(orders[0].filledQty, 10);

    // Verify fills table
    auto fills = app.getOrderService().getFills(app.getDb(), app.getAccountId());
    CHECK(!fills.empty());

    // Verify positions table
    auto positions = app.getPortfolioService().getPositions(app.getDb(), app.getAccountId());
    CHECK_EQUAL(positions.size(), 1);
    CHECK_EQUAL(positions[0].symbol, testSymbol);
    CHECK_EQUAL(positions[0].quantity, 10);
    CHECK(!positions[0].isShort);

    // Verify idempotency check
    CHECK(app.getOrderService().idempotencyKeyExists(app.getDb(), "idemp-001"));
    CHECK(!app.getOrderService().idempotencyKeyExists(app.getDb(), "idemp-999"));
}

// ---------------------------------------------------------------------------
// Test 6: Order Cancellation
// ---------------------------------------------------------------------------
void test_order_cancellation() {
    std::cout << "[Test 6] Order cancellation lifecycle...\n";
    marketsim::AppState app;
    app.initialize(":memory:");
    app.setupAccount("carol", "carol@example.com", "secret1234", 10000000);

    auto* broker = app.getBroker();
    std::string testSymbol = app.getMarket()->allStocks().begin()->first;

    // Place a limit buy far below market (e.g. 1.00 INR) so it won't fill
    auto receipt = broker->placeLimitOrder(execution::OrderSide::Buy, testSymbol, 5, 1.0);
    CHECK_EQUAL(receipt.filledQuantity(), 0);

    app.getOrderService().persistOrder(app.getDb(), app.getAccountId(), receipt);

    // Cancel order
    bool cancelled = broker->cancelOrder(receipt.order.id());
    CHECK(cancelled);

    std::string oidStr = std::to_string(receipt.order.id());
    app.getOrderService().updateOrderStatus(app.getDb(), oidStr, "CANCELLED", "User cancelled");

    auto orderRec = app.getOrderService().getOrder(app.getDb(), app.getAccountId(), oidStr);
    CHECK(orderRec.has_value());
    CHECK_EQUAL(orderRec->status, "CANCELLED");
}

// ---------------------------------------------------------------------------
// Test 7: Complete Restart Restoration & Data Integrity
// ---------------------------------------------------------------------------
void test_restart_restoration() {
    std::cout << "[Test 7] Complete restart restoration and data integrity...\n";
    auto resolvedPath = marketsim::db::resolveDatabasePath("data/test_phase2b_restart.db");
    std::string dbFile = resolvedPath.string();
    std::error_code ec;
    std::filesystem::remove(resolvedPath, ec);

    int64_t initialCapitalPaise = 50000000; // 500,000 INR
    std::string chosenSymbol;
    int filledQty = 0;
    double expectedRemainingCash = 0.0;

    // --- SESSION 1: Create account, place orders, shut down ---
    {
        marketsim::AppState app1;
        app1.initialize(dbFile);

        app1.setupAccount("dave", "dave@example.com", "securepass123", initialCapitalPaise);
        CHECK(app1.isSetupComplete());

        chosenSymbol = app1.getMarket()->allStocks().begin()->first;
        auto receipt = app1.getBroker()->placeMarketOrder(execution::OrderSide::Buy, chosenSymbol, 20);
        CHECK_EQUAL(receipt.filledQuantity(), 20);
        filledQty = receipt.filledQuantity();

        app1.getOrderService().persistOrder(app1.getDb(), app1.getAccountId(), receipt);
        app1.getOrderService().persistFills(app1.getDb(), app1.getAccountId(), receipt,
                                           app1.getLedgerService(), app1.getInstrumentService());

        expectedRemainingCash = app1.getPortfolio()->cash();
        CHECK(expectedRemainingCash < 500000.0);
        CHECK_EQUAL(app1.getPortfolio()->holdingQuantity(chosenSymbol), 20);
    } // app1 destroyed here (server shutdown)

    // --- SESSION 2: Restart server, reload database, verify state ---
    {
        marketsim::AppState app2;
        app2.initialize(dbFile);

        // Verify setup status survived
        CHECK(app2.isSetupComplete());
        CHECK_EQUAL(app2.getUserId(), 1);

        // Verify account details
        auto acc = app2.getAccountService().getAccount(app2.getDb(), 1);
        CHECK(acc.has_value());
        CHECK_EQUAL(acc->initialCapitalPaise, initialCapitalPaise);
        CHECK_EQUAL(acc->currency, "INR");

        // Verify portfolio restored
        CHECK(app2.getPortfolio() != nullptr);
        CHECK_EQUAL(app2.getPortfolio()->holdingQuantity(chosenSymbol), filledQty);

        // Cash balance comparison (allowing standard cent rounding tolerance)
        double restoredCash = app2.getPortfolio()->cash();
        CHECK(std::abs(restoredCash - expectedRemainingCash) < 0.01);

        // Verify positions in DB match portfolio in memory
        auto positions = app2.getPortfolioService().getPositions(app2.getDb(), acc->id);
        CHECK_EQUAL(positions.size(), 1);
        CHECK_EQUAL(positions[0].symbol, chosenSymbol);
        CHECK_EQUAL(positions[0].quantity, 20);

        // Verify trading continues seamlessly on restarted engine
        auto sellReceipt = app2.getBroker()->placeMarketOrder(execution::OrderSide::Sell, chosenSymbol, 10);
        CHECK_EQUAL(sellReceipt.filledQuantity(), 10);
        CHECK_EQUAL(app2.getPortfolio()->holdingQuantity(chosenSymbol), 10);

        app2.getOrderService().persistOrder(app2.getDb(), app2.getAccountId(), sellReceipt);
        app2.getOrderService().persistFills(app2.getDb(), app2.getAccountId(), sellReceipt,
                                           app2.getLedgerService(), app2.getInstrumentService());
    }

    std::filesystem::remove(resolvedPath, ec);
}

// ---------------------------------------------------------------------------
// Main test runner
// ---------------------------------------------------------------------------
int main() {
    std::cout << "====================================================\n";
    std::cout << "  MarketSim Phase 2B Test Suite\n";
    std::cout << "====================================================\n";

    test_schema_migrations();
    test_crypto();
    test_auth_service();
    test_account_and_ledger();
    test_order_and_fill_persistence();
    test_order_cancellation();
    test_restart_restoration();

    std::cout << "====================================================\n";
    std::cout << "Tests run:    " << g_checks_run << "\n";
    std::cout << "Tests failed: " << g_checks_failed << "\n";
    if (g_checks_failed == 0) {
        std::cout << "ALL PHASE 2B TESTS PASSED! [OK]\n";
        return 0;
    } else {
        std::cerr << g_checks_failed << " TESTS FAILED!\n";
        return 1;
    }
}
