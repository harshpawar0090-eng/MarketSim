#pragma once
// backend/api/v1/account_handler.h

#include "../json_utils.h"
#include "../../auth/session_middleware.h"
#include "../../services/app_state.h"
#include "../../vendor/httplib/httplib.h"

namespace marketsim::api::v1 {

inline void registerAccountRoutes(httplib::Server& svr, AppState& app) {
    // GET /api/v1/account
    svr.Get("/api/v1/account", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::lock_guard<std::mutex> lock(app.getMutex());
        auto acc = app.getAccountService().getAccount(app.getDb(), user->id);
        if (!acc) {
            res.status = 404;
            res.set_content(R"({"error":"not_found","message":"Account not found. Please complete setup."})", "application/json");
            return;
        }

        int64_t currentCashPaise = app.getAccountService().currentCashPaise(app.getDb(), acc->id);
        int64_t reservedCashPaise = 0;
        if (app.getBroker()) {
            reservedCashPaise = static_cast<int64_t>(std::llround(app.getBroker()->reservedCash() * 100.0));
        }
        int64_t availableCashPaise = currentCashPaise - reservedCashPaise;

        std::ostringstream ss;
        ss << "{"
           << "\"id\":" << acc->id << ","
           << "\"user_id\":" << acc->userId << ","
           << "\"display_name\":\"" << escapeJsonString(acc->displayName) << "\","
           << "\"currency\":\"" << escapeJsonString(acc->currency) << "\","
           << "\"initial_capital_inr\":\"" << formatInrPaise(acc->initialCapitalPaise) << "\","
           << "\"current_cash_inr\":\"" << formatInrPaise(currentCashPaise) << "\","
           << "\"reserved_cash_inr\":\"" << formatInrPaise(reservedCashPaise) << "\","
           << "\"available_cash_inr\":\"" << formatInrPaise(availableCashPaise) << "\","
           << "\"created_at\":" << acc->createdAt
           << "}";
        res.set_content(ss.str(), "application/json");
    });
}

} // namespace marketsim::api::v1
