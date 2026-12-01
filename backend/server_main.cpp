// backend/server_main.cpp
//
// MarketSim backend server entry point (Phase 1, Phase 2A, Phase 2B).
//
// Features:
// - Health check endpoints: GET /api/health, GET /api/v1/health
// - Authentication: setup-status, setup, login, logout, me
// - Account management: virtual capital, INR balances
// - Cash ledger: append-only financial records
// - Portfolio & positions: summary, holdings, ledger
// - Order & execution lifecycle: market, limit, stop orders, cancellation
// - Trades / fills: full audit history

#include "api/health_handler.h"
#include "api/v1/auth_handler.h"
#include "api/v1/account_handler.h"
#include "api/v1/portfolio_handler.h"
#include "api/v1/orders_handler.h"
#include "api/v1/trades_handler.h"
#include "api/v1/market_handler.h"
#include "api/v1/analytics_handler.h"
#include "services/app_state.h"

// cpp-httplib — single-header HTTP library (vendor/httplib/httplib.h).
#define CPPHTTPLIB_NO_EXCEPTIONS
#include "vendor/httplib/httplib.h"

#include <cstdlib>
#include <iostream>
#include <string>

int main(int /*argc*/, char* /*argv*/[])
{
    // -----------------------------------------------------------------------
    // Configuration — override host/port via environment variables
    // -----------------------------------------------------------------------
    const char* env_host = std::getenv("MARKETSIM_HOST");
    const char* env_port = std::getenv("MARKETSIM_PORT");

    const std::string host = env_host ? env_host : "127.0.0.1";
    const int         port = env_port ? std::atoi(env_port) : 8080;

    // -----------------------------------------------------------------------
    // Application State initialization (SQLite DB, Schema, Trading Engine)
    // -----------------------------------------------------------------------
    marketsim::AppState app;
    try {
        app.initialize();
        std::cout << "[MarketSim backend] Database connected: "
                  << app.getDb().getResolvedPath().string() << "\n"
                  << "[MarketSim backend] SQLite version: "
                  << app.getDb().getSQLiteVersion()
                  << " (schema version " << app.getDb().getUserVersion() << ")\n"
                  << "[MarketSim backend] Setup complete: "
                  << (app.isSetupComplete() ? "yes" : "no (first-launch setup needed)") << "\n";
    } catch (const std::exception& e) {
        std::cerr << "[MarketSim backend] Initialization error: "
                  << e.what() << "\n";
        return 1;
    }

    // -----------------------------------------------------------------------
    // HTTP server configuration
    // -----------------------------------------------------------------------
    httplib::Server svr;

    // CORS preflight / headers support for browser clients
    svr.set_pre_routing_handler([](const httplib::Request& req, httplib::Response& res) {
        res.set_header("Access-Control-Allow-Origin", "*");
        res.set_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE, OPTIONS");
        res.set_header("Access-Control-Allow-Headers", "Content-Type, Authorization");
        if (req.method == "OPTIONS") {
            res.status = 204;
            return httplib::Server::HandlerResponse::Handled;
        }
        return httplib::Server::HandlerResponse::Unhandled;
    });

    // Health endpoints
    svr.Get("/api/health",    marketsim::api::health_handler);
    svr.Get("/api/v1/health", marketsim::api::health_handler);

    // Phase 2B REST API routes
    marketsim::api::v1::registerAuthRoutes(svr, app);
    marketsim::api::v1::registerAccountRoutes(svr, app);
    marketsim::api::v1::registerPortfolioRoutes(svr, app);
    marketsim::api::v1::registerOrderRoutes(svr, app);
    marketsim::api::v1::registerTradesRoutes(svr, app);
    marketsim::api::v1::registerMarketRoutes(svr, app);
    marketsim::api::v1::registerAnalyticsRoutes(svr, app);

    // WebSocket streaming for real-time market data ticks (/ws/quotes)
    auto wsHandler = [&app](const httplib::Request& /*req*/, httplib::ws::WebSocket& ws) {
        uint64_t clientId = app.getWebSocketBroadcaster().registerClient(&ws);
        std::string msg;
        while (ws.is_open()) {
            auto res = ws.read(msg);
            if (res == httplib::ws::ReadResult::Fail) {
                break;
            }
            if (res == httplib::ws::ReadResult::Text && !msg.empty()) {
                app.getWebSocketBroadcaster().handleClientMessage(clientId, msg);
            }
        }
        app.getWebSocketBroadcaster().unregisterClient(clientId);
    };

    svr.WebSocket("/ws/quotes", wsHandler);
    svr.WebSocket("/api/v1/ws/quotes", wsHandler);

    // -----------------------------------------------------------------------
    // 404 fallback for unimplemented routes
    // -----------------------------------------------------------------------
    svr.set_error_handler([](const httplib::Request& req, httplib::Response& res) {
        res.set_content(
            R"({"error":"not_found","path":")" + req.path + R"("})",
            "application/json"
        );
    });

    // -----------------------------------------------------------------------
    // Start listening
    // -----------------------------------------------------------------------
    std::cout << "[MarketSim backend] listening on http://"
              << host << ":" << port << "\n"
              << "[MarketSim backend] health: http://"
              << host << ":" << port << "/api/v1/health\n"
              << "[MarketSim backend] press Ctrl+C to stop\n"
              << std::flush;

    if (!svr.listen(host.c_str(), port)) {
        std::cerr << "[MarketSim backend] ERROR: failed to bind "
                  << host << ":" << port << "\n";
        return 1;
    }

    return 0;
}
