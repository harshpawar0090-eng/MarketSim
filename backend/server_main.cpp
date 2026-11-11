// MarketSim backend entry point.
//
// Phase 1 proof-of-concept: a minimal HTTP server that links marketsim_core
// and serves GET /api/health (and the versioned alias /api/v1/health).
//
// Framework: cpp-httplib (vendor/httplib/httplib.h) — single-header,
// MIT-licensed, Windows/MinGW compatible, zero external dependencies.
//
// Drogon upgrade path: once vcpkg is set up for the project's MinGW toolchain,
// replace this file and the CMake target with the Drogon equivalent.  The rest
// of the backend layer (ApiHandlers, the core library link) stays the same.

#include "api/health_handler.h"
#include "db/database.h"

// cpp-httplib — single-header HTTP library (vendor/httplib/httplib.h).
// _WIN32_WINNT is set to 0x0A00 (Windows 10) via CMake compile definitions
// so CreateFile2 and other Win10 APIs are available. No manual define needed.
#define CPPHTTPLIB_NO_EXCEPTIONS
#include "vendor/httplib/httplib.h"

#include <cstdlib>
#include <iostream>
#include <string>

int main(int /*argc*/, char* /*argv*/[])
{
    // -----------------------------------------------------------------------
    // Configuration — override host/port via environment variables so the
    // binary can be tested without recompiling.
    // -----------------------------------------------------------------------
    const char* env_host = std::getenv("MARKETSIM_HOST");
    const char* env_port = std::getenv("MARKETSIM_PORT");

    const std::string host = env_host ? env_host : "127.0.0.1";
    const int         port = env_port ? std::atoi(env_port) : 8080;

    // -----------------------------------------------------------------------
    // Database initialization (Phase 2A)
    // -----------------------------------------------------------------------
    marketsim::db::Database db;
    try {
        db.open();
        std::cout << "[MarketSim backend] Database connected: "
                  << db.getResolvedPath().string() << "\n"
                  << "[MarketSim backend] SQLite version: "
                  << db.getSQLiteVersion()
                  << " (schema version " << db.getUserVersion() << ")\n";
    } catch (const std::exception& e) {
        std::cerr << "[MarketSim backend] Database initialization error: "
                  << e.what() << "\n";
        return 1;
    }

    // -----------------------------------------------------------------------
    // HTTP server
    // -----------------------------------------------------------------------
    httplib::Server svr;

    // Health endpoints — both the short and versioned forms are supported.
    // The architecture document lists /api/v1/health as the canonical path;
    // /api/health is kept for convenience during development.
    svr.Get("/api/health",    marketsim::api::health_handler);
    svr.Get("/api/v1/health", marketsim::api::health_handler);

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
    // Start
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
