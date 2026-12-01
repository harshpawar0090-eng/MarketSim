#pragma once
// backend/api/v1/portfolio_handler.h

#include "../json_utils.h"
#include "../../auth/session_middleware.h"
#include "../../services/app_state.h"
#include "../../vendor/httplib/httplib.h"

namespace marketsim::api::v1 {

inline void registerPortfolioRoutes(httplib::Server& svr, AppState& app) {
    // GET /api/v1/portfolio/summary
    svr.Get("/api/v1/portfolio/summary", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::lock_guard<std::mutex> lock(app.getMutex());
        auto* port = app.getPortfolio();
        auto* mkt = app.getMarket();
        if (!port || !mkt) {
            res.status = 404;
            res.set_content(R"({"error":"not_found","message":"Trading engine not initialized"})", "application/json");
            return;
        }

        double cash = port->cash();
        double marketValue = portfolio::PortfolioAnalyzer::totalMarketValue(*port, *mkt);
        double realisedPnl = portfolio::PortfolioAnalyzer::totalRealizedPnL(*port);

        // Invested Cost = SUM(quantity * avg purchase price)
        double investedCost = 0.0;
        for (const auto& pos : port->positions()) {
            if (pos.quantity > 0) {
                investedCost += pos.quantity * pos.avgEntryPrice;
            }
        }
        // Unrealised P&L = Current Market Value - Invested Cost
        double unrealisedPnl = marketValue - investedCost;

        // Reserved Cash
        double reservedCash = 0.0;
        if (app.getExecutionService()) {
            reservedCash = app.getExecutionService()->reservedCash();
        }

        // Portfolio Equity = Available Cash + Reserved Cash + Current Market Value
        double totalEquity = cash + reservedCash + marketValue;

        std::ostringstream ss;
        ss << "{"
           << "\"cash_inr\":\"" << formatInrDouble(cash) << "\","
           << "\"reserved_cash_inr\":\"" << formatInrDouble(reservedCash) << "\","
           << "\"invested_cost_inr\":\"" << formatInrDouble(investedCost) << "\","
           << "\"market_value_inr\":\"" << formatInrDouble(marketValue) << "\","
           << "\"total_portfolio_value_inr\":\"" << formatInrDouble(totalEquity) << "\","
           << "\"realised_pnl_inr\":\"" << formatInrDouble(realisedPnl) << "\","
           << "\"unrealised_pnl_inr\":\"" << formatInrDouble(unrealisedPnl) << "\","
           << "\"holdings_count\":" << port->positions().size()
           << "}";
        res.set_content(ss.str(), "application/json");
    });

    // GET /api/v1/portfolio/history
    svr.Get("/api/v1/portfolio/history", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::lock_guard<std::mutex> lock(app.getMutex());
        auto* intel = app.getPortfolioIntelligence();
        if (!intel) {
            res.set_content("[]", "application/json");
            return;
        }

        const auto& hist = intel->history();
        std::ostringstream ss;
        ss << "[";
        for (size_t i = 0; i < hist.size(); ++i) {
            if (i > 0) ss << ",";
            const auto& sn = hist[i];
            char dateBuf[32];
            std::time_t t = sn.timestamp > 0 ? sn.timestamp : std::time(nullptr);
            std::tm tmVal{};
#if defined(_WIN32)
            gmtime_s(&tmVal, &t);
#else
            gmtime_r(&t, &tmVal);
#endif
            std::strftime(dateBuf, sizeof(dateBuf), "%Y-%m-%d", &tmVal);

            double inv = (sn.equity >= sn.unrealizedPnL) ? (sn.equity - sn.unrealizedPnL) : sn.equity;
            ss << "{"
               << "\"date\":\"" << dateBuf << "\","
               << "\"value\":" << sn.equity << ","
               << "\"invested\":" << inv
               << "}";
        }
        ss << "]";
        res.set_content(ss.str(), "application/json");
    });

    // GET /api/v1/portfolio/holdings
    svr.Get("/api/v1/portfolio/holdings", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::lock_guard<std::mutex> lock(app.getMutex());
        auto* port = app.getPortfolio();
        auto* mkt = app.getMarket();
        if (!port || !mkt) {
            res.set_content("[]", "application/json");
            return;
        }

        auto lines = portfolio::PortfolioAnalyzer::holdingsReport(*port, *mkt);
        std::ostringstream ss;
        ss << "[";
        for (size_t i = 0; i < lines.size(); ++i) {
            const auto& line = lines[i];
            if (i > 0) ss << ",";
            ss << "{"
               << "\"symbol\":\"" << escapeJsonString(line.symbol) << "\","
               << "\"quantity\":" << line.quantity << ","
               << "\"avg_cost_inr\":\"" << formatInrDouble(line.avgCost) << "\","
               << "\"current_price_inr\":\"" << formatInrDouble(line.currentPrice) << "\","
               << "\"market_value_inr\":\"" << formatInrDouble(line.marketValue) << "\","
               << "\"unrealised_pnl_inr\":\"" << formatInrDouble(line.unrealizedPnL) << "\","
               << "\"is_short\":" << (line.quantity < 0 ? "true" : "false")
               << "}";
        }
        ss << "]";
        res.set_content(ss.str(), "application/json");
    });

    // GET /api/v1/portfolio/ledger
    svr.Get("/api/v1/portfolio/ledger", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        int limit = 50;
        int offset = 0;
        if (req.has_param("limit")) {
            try { limit = std::stoi(req.get_param_value("limit")); } catch (...) {}
        }
        if (req.has_param("offset")) {
            try { offset = std::stoi(req.get_param_value("offset")); } catch (...) {}
        }

        std::lock_guard<std::mutex> lock(app.getMutex());
        auto entries = app.getLedgerService().getHistory(app.getDb(), app.getAccountId(), limit, offset);

        std::ostringstream ss;
        ss << "[";
        for (size_t i = 0; i < entries.size(); ++i) {
            const auto& e = entries[i];
            if (i > 0) ss << ",";
            ss << "{"
               << "\"id\":" << e.id << ","
               << "\"entry_type\":\"" << escapeJsonString(e.entryType) << "\","
               << "\"amount_inr\":\"" << formatInrPaise(e.amountPaise) << "\","
               << "\"balance_after_inr\":\"" << formatInrPaise(e.balanceAfterPaise) << "\","
               << "\"reference_id\":\"" << escapeJsonString(e.referenceId) << "\","
               << "\"description\":\"" << escapeJsonString(e.description) << "\","
               << "\"created_at\":" << e.createdAt
               << "}";
        }
        ss << "]";
        res.set_content(ss.str(), "application/json");
    });
}

} // namespace marketsim::api::v1
