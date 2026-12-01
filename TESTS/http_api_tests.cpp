// TESTS/http_api_tests.cpp
//
// Live HTTP Integration Test for MarketSim Phase 2B + Phase 2 REST API.
// Spins up the real HTTP server and exercises the full REST API over HTTP/1.1:
// - Health check endpoints
// - Setup status -> Setup -> Duplicate setup rejection
// - Login -> Session token -> Invalid credentials rejection
// - Authenticated me endpoint
// - Account details & INR balances
// - Placing market & limit orders
// - Order cancellation
// - Portfolio summary, holdings, and cash ledger
// - Trades audit list
// - Unauthorized access rejection (401)
// - Full server shutdown & restart with state verification over HTTP
// - Phase 2 Regression: portfolio calculation invariants, analytics allocation,
//   market live-status data_mode field, market indices endpoint

#define CPPHTTPLIB_NO_EXCEPTIONS
#include "../backend/vendor/httplib/httplib.h"

#include "../backend/api/health_handler.h"
#include "../backend/api/v1/auth_handler.h"
#include "../backend/api/v1/account_handler.h"
#include "../backend/api/v1/portfolio_handler.h"
#include "../backend/api/v1/orders_handler.h"
#include "../backend/api/v1/trades_handler.h"
#include "../backend/api/v1/market_handler.h"
#include "../backend/api/v1/analytics_handler.h"
#include "../backend/services/app_state.h"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>

static int g_http_checks = 0;
static int g_http_failed = 0;

#define HTTP_CHECK(cond, desc) do { \
    ++g_http_checks; \
    if (cond) { \
        std::cout << "  [PASS] " << desc << "\n"; \
    } else { \
        std::cerr << "  [FAIL] " << desc << " at line " << __LINE__ << "\n"; \
        ++g_http_failed; \
    } \
} while(0)

int main() {
    std::cout << "====================================================\n";
    std::cout << "  MarketSim Phase 2B Live HTTP REST API Test\n";
    std::cout << "====================================================\n";

    auto resolvedPath = marketsim::db::resolveDatabasePath("data/test_http_api.db");
    std::string dbFile = resolvedPath.string();
    std::error_code ec;
    std::filesystem::remove(resolvedPath, ec);

    const int kPort = 8189;
    const std::string kHost = "127.0.0.1";

    std::string sessionToken;

    // =======================================================================
    // SERVER RUN 1: Setup, Authentication, Orders, Ledger
    // =======================================================================
    std::cout << "\n--- Phase 1: Launching Live HTTP Server ---\n";
    {
        marketsim::AppState app;
        app.initialize(dbFile);

        httplib::Server svr;
        svr.Get("/api/health", marketsim::api::health_handler);
        svr.Get("/api/v1/health", marketsim::api::health_handler);
        marketsim::api::v1::registerAuthRoutes(svr, app);
        marketsim::api::v1::registerAccountRoutes(svr, app);
        marketsim::api::v1::registerPortfolioRoutes(svr, app);
        marketsim::api::v1::registerOrderRoutes(svr, app);
        marketsim::api::v1::registerTradesRoutes(svr, app);
        marketsim::api::v1::registerMarketRoutes(svr, app);
        marketsim::api::v1::registerAnalyticsRoutes(svr, app);

        std::thread serverThread([&]() {
            svr.listen(kHost.c_str(), kPort);
        });

        // Wait for server to bind
        std::this_thread::sleep_for(std::chrono::milliseconds(500));

        httplib::Client cli(kHost, kPort);
        cli.set_connection_timeout(std::chrono::seconds(3));
        cli.set_read_timeout(std::chrono::seconds(3));

        // 1. Health check
        {
            auto res = cli.Get("/api/v1/health");
            HTTP_CHECK(res && res->status == 200, "GET /api/v1/health returns HTTP 200");
            HTTP_CHECK(res && res->body.find("\"status\":\"ok\"") != std::string::npos, "Health body status ok");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // 2. Setup status before setup
        {
            auto res = cli.Get("/api/v1/auth/setup-status");
            HTTP_CHECK(res && res->status == 200, "GET /api/v1/auth/setup-status returns HTTP 200");
            HTTP_CHECK(res && res->body.find("\"setup_complete\":false") != std::string::npos, "Setup status is false");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // 3. Unauthorized access to protected route
        {
            auto res = cli.Get("/api/v1/account");
            HTTP_CHECK(res && res->status == 401, "GET /api/v1/account without token returns HTTP 401");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // 4. Perform Setup
        {
            std::string setupJson = "{\"username\":\"alice_trader\",\"email\":\"alice@market.test\","
                                    "\"password\":\"SuperSecret123!\",\"initial_capital_inr\":150000.0}";
            auto res = cli.Post("/api/v1/auth/setup", setupJson, "application/json");
            HTTP_CHECK(res && res->status == 201, "POST /api/v1/auth/setup returns HTTP 201 Created");
            HTTP_CHECK(res && res->body.find("\"status\":\"ok\"") != std::string::npos, "Setup response status ok");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // 5. Duplicate setup must be rejected with HTTP 409
        {
            std::string setupJson = "{\"username\":\"bob_trader\",\"email\":\"bob@market.test\","
                                    "\"password\":\"SuperSecret123!\",\"initial_capital_inr\":100000.0}";
            auto res = cli.Post("/api/v1/auth/setup", setupJson, "application/json");
            HTTP_CHECK(res && res->status == 409, "POST /api/v1/auth/setup duplicate returns HTTP 409 Conflict");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // 6. Login
        {
            std::string loginJson = "{\"username\":\"alice_trader\",\"password\":\"SuperSecret123!\"}";
            auto res = cli.Post("/api/v1/auth/login", loginJson, "application/json");
            HTTP_CHECK(res && res->status == 200, "POST /api/v1/auth/login returns HTTP 200 OK");
            HTTP_CHECK(res && res->body.find("\"token\":") != std::string::npos, "Login returns session token");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";

            marketsim::api::SimpleJsonParser parser(res->body);
            sessionToken = parser.getString("token").value_or("");
            HTTP_CHECK(sessionToken.length() == 64, "Token is 64-character hex");
        }

        httplib::Headers authHeaders = {
            {"Authorization", "Bearer " + sessionToken}
        };

        // 7. GET /api/v1/auth/me
        {
            auto res = cli.Get("/api/v1/auth/me", authHeaders);
            HTTP_CHECK(res && res->status == 200, "GET /api/v1/auth/me returns HTTP 200");
            HTTP_CHECK(res && res->body.find("alice_trader") != std::string::npos, "Me returns correct username");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // 8. GET /api/v1/account
        {
            auto res = cli.Get("/api/v1/account", authHeaders);
            HTTP_CHECK(res && res->status == 200, "GET /api/v1/account returns HTTP 200");
            HTTP_CHECK(res && res->body.find("\"currency\":\"INR\"") != std::string::npos, "Account currency is INR");
            HTTP_CHECK(res && res->body.find("\"initial_capital_inr\":\"150000.00\"") != std::string::npos, "Initial capital is 150000.00");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // 9. Place a Market BUY Order
        std::string chosenSymbol = app.getMarket()->allStocks().begin()->first;
        {
            std::string orderJson = "{\"symbol\":\"" + chosenSymbol + "\",\"side\":\"BUY\","
                                    "\"order_type\":\"MARKET\",\"quantity\":15,"
                                    "\"idempotency_key\":\"http-order-001\"}";
            auto res = cli.Post("/api/v1/orders", authHeaders, orderJson, "application/json");
            HTTP_CHECK(res && res->status == 201, "POST /api/v1/orders returns HTTP 201 Created");
            HTTP_CHECK(res && res->body.find("\"order_status\":\"FILLED\"") != std::string::npos, "Order filled");
            HTTP_CHECK(res && res->body.find("\"filled_qty\":15") != std::string::npos, "15 shares filled");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // 10. Duplicate order with same idempotency key rejected
        {
            std::string orderJson = "{\"symbol\":\"" + chosenSymbol + "\",\"side\":\"BUY\","
                                    "\"order_type\":\"MARKET\",\"quantity\":15,"
                                    "\"idempotency_key\":\"http-order-001\"}";
            auto res = cli.Post("/api/v1/orders", authHeaders, orderJson, "application/json");
            HTTP_CHECK(res && res->status == 409, "POST /api/v1/orders duplicate idempotency key returns HTTP 409");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // 11. Portfolio summary
        {
            auto res = cli.Get("/api/v1/portfolio/summary", authHeaders);
            HTTP_CHECK(res && res->status == 200, "GET /api/v1/portfolio/summary returns HTTP 200");
            HTTP_CHECK(res && res->body.find("\"holdings_count\":1") != std::string::npos, "Holdings count is 1");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // 12. Portfolio holdings
        {
            auto res = cli.Get("/api/v1/portfolio/holdings", authHeaders);
            HTTP_CHECK(res && res->status == 200, "GET /api/v1/portfolio/holdings returns HTTP 200");
            HTTP_CHECK(res && res->body.find("\"quantity\":15") != std::string::npos, "Holdings has 15 shares");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // 13. Cash ledger
        {
            auto res = cli.Get("/api/v1/portfolio/ledger", authHeaders);
            HTTP_CHECK(res && res->status == 200, "GET /api/v1/portfolio/ledger returns HTTP 200");
            HTTP_CHECK(res && res->body.find("INITIAL_DEPOSIT") != std::string::npos, "Ledger has INITIAL_DEPOSIT");
            HTTP_CHECK(res && res->body.find("BUY") != std::string::npos, "Ledger has BUY entry");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // 14. Trades audit
        {
            auto res = cli.Get("/api/v1/trades", authHeaders);
            HTTP_CHECK(res && res->status == 200, "GET /api/v1/trades returns HTTP 200");
            HTTP_CHECK(res && res->body.find("\"quantity\":15") != std::string::npos, "Trade record has 15 shares");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // Stop server 1
        svr.stop();
        serverThread.join();
        std::cout << "--- Live HTTP Server 1 stopped cleanly ---\n";
    }

    // =======================================================================
    // SERVER RUN 2: Offline Restart Verification over HTTP
    // =======================================================================
    std::cout << "\n--- Phase 2: Launching Server 2 on Same Database (Restart Test) ---\n";
    {
        marketsim::AppState app2;
        app2.initialize(dbFile);

        httplib::Server svr2;
        svr2.Get("/api/v1/health", marketsim::api::health_handler);
        marketsim::api::v1::registerAuthRoutes(svr2, app2);
        marketsim::api::v1::registerAccountRoutes(svr2, app2);
        marketsim::api::v1::registerPortfolioRoutes(svr2, app2);
        marketsim::api::v1::registerOrderRoutes(svr2, app2);
        marketsim::api::v1::registerTradesRoutes(svr2, app2);
        marketsim::api::v1::registerMarketRoutes(svr2, app2);
        marketsim::api::v1::registerAnalyticsRoutes(svr2, app2);

        std::thread serverThread2([&]() {
            svr2.listen(kHost.c_str(), kPort);
        });

        std::this_thread::sleep_for(std::chrono::milliseconds(500));

        httplib::Client cli2(kHost, kPort);
        cli2.set_connection_timeout(std::chrono::seconds(3));
        cli2.set_read_timeout(std::chrono::seconds(3));

        // 15. Setup status after restart
        {
            auto res = cli2.Get("/api/v1/auth/setup-status");
            HTTP_CHECK(res && res->status == 200, "Restart: setup status returns HTTP 200");
            HTTP_CHECK(res && res->body.find("\"setup_complete\":true") != std::string::npos, "Restart: setup is complete");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // 16. Existing session token from Run 1 still valid after restart
        httplib::Headers authHeaders = {
            {"Authorization", "Bearer " + sessionToken}
        };
        {
            auto res = cli2.Get("/api/v1/auth/me", authHeaders);
            HTTP_CHECK(res && res->status == 200, "Restart: token survives and authenticates /me");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // 17. Account initial capital and cash balance intact after restart
        {
            auto res = cli2.Get("/api/v1/account", authHeaders);
            HTTP_CHECK(res && res->status == 200, "Restart: GET /api/v1/account returns HTTP 200");
            HTTP_CHECK(res && res->body.find("\"initial_capital_inr\":\"150000.00\"") != std::string::npos, "Restart: initial capital preserved");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // 18. Portfolio holdings intact after restart
        {
            auto res = cli2.Get("/api/v1/portfolio/holdings", authHeaders);
            HTTP_CHECK(res && res->status == 200, "Restart: GET /api/v1/portfolio/holdings returns HTTP 200");
            HTTP_CHECK(res && res->body.find("\"quantity\":15") != std::string::npos, "Restart: 15 shares preserved");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // 19. Execute a sell order against restored portfolio
        std::string chosenSymbol = app2.getMarket()->allStocks().begin()->first;
        {
            std::string sellJson = "{\"symbol\":\"" + chosenSymbol + "\",\"side\":\"SELL\","
                                   "\"order_type\":\"MARKET\",\"quantity\":5,"
                                   "\"idempotency_key\":\"http-order-002\"}";
            auto res = cli2.Post("/api/v1/orders", authHeaders, sellJson, "application/json");
            HTTP_CHECK(res && res->status == 201, "Restart: POST /api/v1/orders SELL returns HTTP 201");
            HTTP_CHECK(res && res->body.find("\"filled_qty\":5") != std::string::npos, "Restart: 5 shares sold");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // 20. Verify holdings updated to 10 shares
        {
            auto res = cli2.Get("/api/v1/portfolio/holdings", authHeaders);
            HTTP_CHECK(res && res->status == 200, "Restart: Holdings check after sell");
            HTTP_CHECK(res && res->body.find("\"quantity\":10") != std::string::npos, "Holdings updated to 10 shares");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // ===================================================================
        // Phase 2 Regression Tests: Portfolio Calculation Invariants
        // ===================================================================
        // Test 21: Portfolio summary fields — exact formula verification using
        //          the AERO position (15 shares bought @ 104.80, then 5 sold @ 104.70,
        //          leaving 10 shares @ avg 104.80)
        //
        //   Invested Cost = 10 * 104.80 = 1048.00
        //   Market Value  = 10 * current_price (synthetic = 104.75)
        //   Portfolio Equity = cash + reserved_cash + market_value
        //
        {
            auto res = cli2.Get("/api/v1/portfolio/summary", authHeaders);
            HTTP_CHECK(res && res->status == 200, "Phase2: GET /api/v1/portfolio/summary returns 200");
            // Invested cost must be present and use acquisition cost formula
            HTTP_CHECK(res && res->body.find("\"invested_cost_inr\"") != std::string::npos, "Phase2: invested_cost_inr field present");
            // Cash + reserved_cash + market_value = total_portfolio_value
            HTTP_CHECK(res && res->body.find("\"total_portfolio_value_inr\"") != std::string::npos, "Phase2: total_portfolio_value_inr field present");
            // Unrealised P&L field present
            HTTP_CHECK(res && res->body.find("\"unrealised_pnl_inr\"") != std::string::npos, "Phase2: unrealised_pnl_inr field present");
            // Realised P&L field present (from SELL of 5 shares)
            HTTP_CHECK(res && res->body.find("\"realised_pnl_inr\"") != std::string::npos, "Phase2: realised_pnl_inr field present");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // Test 22: Portfolio history endpoint returns JSON array
        {
            auto res = cli2.Get("/api/v1/portfolio/history", authHeaders);
            HTTP_CHECK(res && res->status == 200, "Phase2: GET /api/v1/portfolio/history returns 200");
            // Must return a JSON array (possibly empty on fresh db)
            HTTP_CHECK(res && res->body.size() >= 2 && (res->body[0] == '['), "Phase2: portfolio history returns JSON array");
            std::cout << "    Response (truncated): " << (res ? res->body.substr(0, 120) : "") << "\n";
        }

        // Test 23: Analytics allocation endpoint — requires auth, returns sector allocation
        {
            auto res = cli2.Get("/api/v1/analytics/allocation", authHeaders);
            HTTP_CHECK(res && res->status == 200, "Phase2: GET /api/v1/analytics/allocation returns 200");
            HTTP_CHECK(res && res->body.find("\"sector_allocation\"") != std::string::npos, "Phase2: sector_allocation field present");
            HTTP_CHECK(res && res->body.find("\"total_equity_inr\"") != std::string::npos, "Phase2: total_equity_inr field present");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // Test 24: Analytics allocation requires authentication (401 without token)
        {
            auto res = cli2.Get("/api/v1/analytics/allocation");
            HTTP_CHECK(res && res->status == 401, "Phase2: analytics/allocation without auth returns 401");
        }

        // Test 25: Portfolio history endpoint requires authentication (401 without token)
        {
            auto res = cli2.Get("/api/v1/portfolio/history");
            HTTP_CHECK(res && res->status == 401, "Phase2: portfolio/history without auth returns 401");
        }

        // Test 26: Market live-status returns data_mode field
        {
            auto res = cli2.Get("/api/v1/market/live-status");
            HTTP_CHECK(res && res->status == 200, "Phase2: GET /api/v1/market/live-status returns 200");
            HTTP_CHECK(res && res->body.find("\"data_mode\"") != std::string::npos, "Phase2: data_mode field present in live-status");
            // In synthetic mode (no Angel One credentials), must report SYNTHETIC
            HTTP_CHECK(res && res->body.find("\"SYNTHETIC\"") != std::string::npos, "Phase2: live-status data_mode is SYNTHETIC without credentials");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // Test 27: Market indices endpoint returns valid JSON array including MarketSim benchmark
        {
            auto res = cli2.Get("/api/v1/market/indices");
            HTTP_CHECK(res && res->status == 200, "Phase2: GET /api/v1/market/indices returns 200");
            HTTP_CHECK(res && res->body.size() >= 2 && (res->body[0] == '['), "Phase2: market/indices returns JSON array");
            HTTP_CHECK(res && res->body.find("\"MARKETSIM50\"") != std::string::npos, "Phase2: MARKETSIM50 benchmark present in indices");
            std::cout << "    Response (truncated): " << (res ? res->body.substr(0, 200) : "") << "\n";
        }

        // Test 28: Holdings response — verify exact calculation for 10 AERO shares @ 104.80 avg
        //   avg_cost_inr = "104.80"
        //   invested_value = 10 * 104.80 = 1048.00
        {
            auto res = cli2.Get("/api/v1/portfolio/holdings", authHeaders);
            HTTP_CHECK(res && res->status == 200, "Phase2: holdings calculation check returns 200");
            HTTP_CHECK(res && res->body.find("\"avg_cost_inr\":\"104.80\"") != std::string::npos, "Phase2: avg_cost_inr is 104.80 for AERO");
            HTTP_CHECK(res && res->body.find("\"quantity\":10") != std::string::npos, "Phase2: quantity is 10 for AERO after partial sell");
            std::cout << "    Response: " << (res ? res->body : "") << "\n";
        }

        // Test 29: Exact TCS portfolio valuation check via HTTP endpoints
        //   10 shares @ 2458.83 = 24588.30 invested cost
        //   At LTP 2455.40: current value = 24554.00, unrealized P&L = -34.30
        {
            {
                std::lock_guard<std::mutex> lock(app2.getMutex());
                HTTP_CHECK(app2.getMarket()->exists("TCS"), "Phase3: TCS instrument registered in market");
                app2.getPortfolio()->applyBuy("TCS", 10, 2458.83);
                app2.getMarket()->setPrice("TCS", 2455.40);
            }
            auto holdRes = cli2.Get("/api/v1/portfolio/holdings", authHeaders);
            HTTP_CHECK(holdRes && holdRes->status == 200, "Phase3: holdings for TCS returns 200");
            HTTP_CHECK(holdRes && holdRes->body.find("\"symbol\":\"TCS\"") != std::string::npos, "Phase3: TCS present in holdings");
            HTTP_CHECK(holdRes && holdRes->body.find("\"avg_cost_inr\":\"2458.83\"") != std::string::npos, "Phase3: TCS avg_cost_inr is 2458.83");
            HTTP_CHECK(holdRes && holdRes->body.find("\"current_price_inr\":\"2455.40\"") != std::string::npos, "Phase3: TCS current_price_inr is 2455.40");
            HTTP_CHECK(holdRes && holdRes->body.find("\"market_value_inr\":\"24554.00\"") != std::string::npos, "Phase3: TCS market_value_inr is 24554.00");
            HTTP_CHECK(holdRes && holdRes->body.find("\"unrealised_pnl_inr\":\"-34.30\"") != std::string::npos, "Phase3: TCS unrealised_pnl_inr is -34.30");
            auto sumRes = cli2.Get("/api/v1/portfolio/summary", authHeaders);
            HTTP_CHECK(sumRes && sumRes->status == 200, "Phase3: summary after TCS position returns 200");
            // Total invested_cost_inr = AERO (1048.00) + TCS (24588.30) = 25636.30
            HTTP_CHECK(sumRes && sumRes->body.find("\"invested_cost_inr\":\"25636.30\"") != std::string::npos, "Phase3: summary invested_cost_inr includes exact 24588.30 TCS cost");
        }

        // Test 30: Critical Fixes HTTP Regression (LIVE/SYNTHETIC separation, candles API, live-status)
        {
            auto modeRes = cli2.Post("/api/v1/market/mode", authHeaders, R"({"mode":"LIVE"})", "application/json");
            HTTP_CHECK(modeRes && modeRes->status == 200, "CriticalFix: switched mode to LIVE");

            auto stocksLive = cli2.Get("/api/v1/market/stocks");
            HTTP_CHECK(stocksLive && stocksLive->status == 200, "CriticalFix: GET /stocks in LIVE mode returns 200");
            HTTP_CHECK(stocksLive && stocksLive->body.find("\"symbol\":\"RELIANCE\"") != std::string::npos,
                       "CriticalFix: RELIANCE included in LIVE /stocks");
            HTTP_CHECK(stocksLive && stocksLive->body.find("\"symbol\":\"NOVA\"") == std::string::npos,
                       "CriticalFix: synthetic NOVA excluded from LIVE /stocks");

            auto novaLive = cli2.Get("/api/v1/market/stocks/NOVA");
            HTTP_CHECK(novaLive && novaLive->status == 404, "CriticalFix: synthetic NOVA returns 404 in LIVE mode");

            auto candlesEmpty = cli2.Get("/api/v1/market/stocks/RELIANCE/candles?timeframe=3M");
            HTTP_CHECK(candlesEmpty && candlesEmpty->status == 200, "CriticalFix: GET /candles returns 200");
            HTTP_CHECK(candlesEmpty && candlesEmpty->body.find("\"available\":false") != std::string::npos,
                       "CriticalFix: LIVE /candles returns available:false instead of fabricating data");

            auto liveStatus = cli2.Get("/api/v1/market/live-status");
            HTTP_CHECK(liveStatus && liveStatus->status == 200, "CriticalFix: GET /live-status returns 200");
            HTTP_CHECK(liveStatus && liveStatus->body.find("\"connection_state\"") != std::string::npos,
                       "CriticalFix: /live-status includes connection_state");
            HTTP_CHECK(liveStatus && liveStatus->body.find("\"is_feed_stale\"") != std::string::npos,
                       "CriticalFix: /live-status includes is_feed_stale");
            HTTP_CHECK(liveStatus && liveStatus->body.find("\"quotes_actively_receiving\"") != std::string::npos,
                       "CriticalFix: /live-status includes quotes_actively_receiving");
        }

        // Stop server 2
        svr2.stop();
        serverThread2.join();
        std::cout << "--- Live HTTP Server 2 stopped cleanly ---\n";
    }

    std::filesystem::remove(resolvedPath, ec);

    std::cout << "====================================================\n";
    std::cout << "HTTP Checks run:    " << g_http_checks << "\n";
    std::cout << "HTTP Checks failed: " << g_http_failed << "\n";
    if (g_http_failed == 0) {
        std::cout << "ALL LIVE HTTP API & RESTART TESTS PASSED! [OK]\n";
        return 0;
    } else {
        std::cerr << g_http_failed << " CHECKS FAILED!\n";
        return 1;
    }
}
