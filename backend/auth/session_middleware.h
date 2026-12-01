#pragma once
// backend/auth/session_middleware.h

#include "auth_service.h"
#include "../vendor/httplib/httplib.h"

#include <optional>
#include <string>

namespace marketsim::auth {

inline std::optional<std::string> extractBearerToken(const httplib::Request& req) {
    if (!req.has_header("Authorization")) {
        return std::nullopt;
    }
    std::string authHeader = req.get_header_value("Authorization");
    const std::string prefix = "Bearer ";
    if (authHeader.rfind(prefix, 0) == 0) {
        return authHeader.substr(prefix.length());
    }
    return std::nullopt;
}

inline std::optional<UserRecord> requireAuth(const httplib::Request& req,
                                             httplib::Response& res,
                                             db::Database& db,
                                             AuthService& auth) {
    auto token = extractBearerToken(req);
    if (!token) {
        res.status = 401;
        res.set_content(R"({"error":"unauthorized","message":"Missing or invalid Authorization header"})",
                        "application/json");
        return std::nullopt;
    }

    auto user = auth.validateSession(db, *token);
    if (!user) {
        res.status = 401;
        res.set_content(R"({"error":"unauthorized","message":"Invalid or expired session token"})",
                        "application/json");
        return std::nullopt;
    }

    return user;
}

} // namespace marketsim::auth
