#pragma once
// backend/api/health_handler.h
//
// GET /api/health  (and /api/v1/health)
//
// Returns:
//   HTTP 200  Content-Type: application/json
//   {"status":"ok","application":"MarketSim"}

// cpp-httplib — _WIN32_WINNT is set to 0x0A00 via CMake compile definitions.
#define CPPHTTPLIB_NO_EXCEPTIONS
#include "../vendor/httplib/httplib.h"

namespace marketsim::api {

/// Handles both /api/health and /api/v1/health.
/// Intentionally a free function so it can be used as a plain callback
/// without any object lifecycle complexity at this phase.
inline void health_handler(const httplib::Request& /*req*/,
                            httplib::Response& res)
{
    res.set_content(
        R"({"status":"ok","application":"MarketSim"})",
        "application/json"
    );
    res.status = 200;
}

} // namespace marketsim::api
