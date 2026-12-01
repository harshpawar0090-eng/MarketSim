#pragma once
// backend/api/v1/auth_handler.h

#include "../json_utils.h"
#include "../../auth/session_middleware.h"
#include "../../services/app_state.h"
#include "../../vendor/httplib/httplib.h"

#include <cmath>

namespace marketsim::api::v1 {

inline void registerAuthRoutes(httplib::Server& svr, AppState& app) {
    // GET /api/v1/auth/setup-status
    svr.Get("/api/v1/auth/setup-status", [&app](const httplib::Request&, httplib::Response& res) {
        bool complete = app.isSetupComplete();
        std::string json = std::string("{\"setup_complete\":") + (complete ? "true" : "false") + "}";
        res.set_content(json, "application/json");
    });

    // POST /api/v1/auth/setup
    svr.Post("/api/v1/auth/setup", [&app](const httplib::Request& req, httplib::Response& res) {
        SimpleJsonParser parser(req.body);
        auto username = parser.getString("username");
        auto email = parser.getString("email").value_or("");
        auto password = parser.getString("password");
        auto capitalInr = parser.getDouble("initial_capital_inr").value_or(100000.0);

        if (!username || username->empty()) {
            res.status = 400;
            res.set_content(R"({"error":"bad_request","message":"Username is required"})", "application/json");
            return;
        }
        if (!password || password->length() < 8) {
            res.status = 400;
            res.set_content(R"({"error":"bad_request","message":"Password must be at least 8 characters"})", "application/json");
            return;
        }
        if (capitalInr <= 0.0) {
            res.status = 400;
            res.set_content(R"({"error":"bad_request","message":"Initial capital must be positive"})", "application/json");
            return;
        }

        if (app.isSetupComplete()) {
            res.status = 409;
            res.set_content(R"({"error":"conflict","message":"Application user already exists"})", "application/json");
            return;
        }

        int64_t capitalPaise = static_cast<int64_t>(std::llround(capitalInr * 100.0));
        try {
            app.setupAccount(*username, email, *password, capitalPaise);

            // Auto-login to give a session token
            auto session = app.getAuth().login(app.getDb(), *username, *password);
            std::string tokenStr = session ? session->token : "";
            int64_t expiresAt = session ? session->expiresAt : 0;

            std::ostringstream ss;
            ss << "{"
               << "\"status\":\"ok\","
               << "\"message\":\"Account created successfully\","
               << "\"token\":\"" << tokenStr << "\","
               << "\"expires_at\":" << expiresAt << ","
               << "\"user\":{"
               << "\"id\":" << app.getUserId() << ","
               << "\"username\":\"" << escapeJsonString(*username) << "\","
               << "\"email\":\"" << escapeJsonString(email) << "\""
               << "}"
               << "}";
            res.status = 201;
            res.set_content(ss.str(), "application/json");
        } catch (const std::exception& e) {
            res.status = 500;
            res.set_content(std::string("{\"error\":\"server_error\",\"message\":\"") + escapeJsonString(e.what()) + "\"}",
                            "application/json");
        }
    });

    // POST /api/v1/auth/login
    svr.Post("/api/v1/auth/login", [&app](const httplib::Request& req, httplib::Response& res) {
        SimpleJsonParser parser(req.body);
        auto username = parser.getString("username");
        auto password = parser.getString("password");

        if (!username || !password) {
            res.status = 400;
            res.set_content(R"({"error":"bad_request","message":"Username and password required"})", "application/json");
            return;
        }

        auto session = app.getAuth().login(app.getDb(), *username, *password);
        if (!session) {
            res.status = 401;
            res.set_content(R"({"error":"unauthorized","message":"Invalid username or password"})", "application/json");
            return;
        }

        std::ostringstream ss;
        ss << "{"
           << "\"token\":\"" << session->token << "\","
           << "\"expires_at\":" << session->expiresAt << ","
           << "\"user\":{"
           << "\"id\":" << session->userId << ","
           << "\"username\":\"" << escapeJsonString(*username) << "\""
           << "}"
           << "}";
        res.set_content(ss.str(), "application/json");
    });

    // POST /api/v1/auth/logout
    svr.Post("/api/v1/auth/logout", [&app](const httplib::Request& req, httplib::Response& res) {
        auto token = auth::extractBearerToken(req);
        if (!token) {
            res.status = 401;
            res.set_content(R"({"error":"unauthorized","message":"Missing Authorization header"})", "application/json");
            return;
        }

        app.getAuth().logout(app.getDb(), *token);
        res.set_content(R"({"status":"ok","message":"Logged out successfully"})", "application/json");
    });

    // GET /api/v1/auth/me
    svr.Get("/api/v1/auth/me", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::ostringstream ss;
        ss << "{"
           << "\"id\":" << user->id << ","
           << "\"username\":\"" << escapeJsonString(user->username) << "\","
           << "\"email\":\"" << escapeJsonString(user->email) << "\","
           << "\"created_at\":" << user->createdAt << ","
           << "\"is_active\":" << (user->isActive ? "true" : "false")
           << "}";
        res.set_content(ss.str(), "application/json");
    });
}

} // namespace marketsim::api::v1
