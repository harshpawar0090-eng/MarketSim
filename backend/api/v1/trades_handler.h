#pragma once
// backend/api/v1/trades_handler.h

#include "../json_utils.h"
#include "../../auth/session_middleware.h"
#include "../../services/app_state.h"
#include "../../vendor/httplib/httplib.h"

namespace marketsim::api::v1 {

inline void registerTradesRoutes(httplib::Server& svr, AppState& app) {
    // GET /api/v1/trades
    svr.Get("/api/v1/trades", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        int limit = 100;
        int offset = 0;
        if (req.has_param("limit")) {
            try { limit = std::stoi(req.get_param_value("limit")); } catch (...) {}
        }
        if (req.has_param("offset")) {
            try { offset = std::stoi(req.get_param_value("offset")); } catch (...) {}
        }

        std::lock_guard<std::mutex> lock(app.getMutex());
        auto fills = app.getOrderService().getFills(app.getDb(), app.getAccountId(), limit, offset);

        std::ostringstream ss;
        ss << "[";
        for (size_t i = 0; i < fills.size(); ++i) {
            const auto& f = fills[i];
            if (i > 0) ss << ",";
            ss << "{"
               << "\"id\":" << f.id << ","
               << "\"fill_id\":" << f.fillId << ","
               << "\"order_id\":\"" << escapeJsonString(f.orderId) << "\","
               << "\"symbol\":\"" << escapeJsonString(f.symbol) << "\","
               << "\"side\":\"" << escapeJsonString(f.side) << "\","
               << "\"quantity\":" << f.quantity << ","
               << "\"price_inr\":\"" << formatInrPaise(f.pricePaise) << "\","
               << "\"total_value_inr\":\"" << formatInrPaise(f.pricePaise * f.quantity) << "\","
               << "\"filled_at\":" << f.filledAt
               << "}";
        }
        ss << "]";
        res.set_content(ss.str(), "application/json");
    });
}

} // namespace marketsim::api::v1
