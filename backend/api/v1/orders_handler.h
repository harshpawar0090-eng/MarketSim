#pragma once
// backend/api/v1/orders_handler.h

#include "../json_utils.h"
#include "../../auth/session_middleware.h"
#include "../../services/app_state.h"
#include "../../vendor/httplib/httplib.h"

namespace marketsim::api::v1 {

inline void registerOrderRoutes(httplib::Server& svr, AppState& app) {
    // GET /api/v1/orders
    svr.Get("/api/v1/orders", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::string statusFilter = "";
        if (req.has_param("status")) {
            statusFilter = req.get_param_value("status");
        }

        std::lock_guard<std::mutex> lock(app.getMutex());
        auto orders = app.getOrderService().getOrders(app.getDb(), app.getAccountId(), statusFilter);

        std::ostringstream ss;
        ss << "[";
        for (size_t i = 0; i < orders.size(); ++i) {
            const auto& o = orders[i];
            if (i > 0) ss << ",";
            ss << "{"
               << "\"order_id\":\"" << escapeJsonString(o.order_id) << "\","
               << "\"symbol\":\"" << escapeJsonString(o.symbol) << "\","
               << "\"side\":\"" << escapeJsonString(o.side) << "\","
               << "\"order_type\":\"" << escapeJsonString(o.orderType) << "\","
               << "\"status\":\"" << escapeJsonString(o.status) << "\","
               << "\"requested_qty\":" << o.requestedQty << ","
               << "\"filled_qty\":" << o.filledQty << ","
               << "\"remaining_qty\":" << o.remainingQty << ",";
            if (o.limitPricePaise) {
                ss << "\"limit_price_inr\":\"" << formatInrPaise(*o.limitPricePaise) << "\",";
            } else {
                ss << "\"limit_price_inr\":null,";
            }
            if (o.triggerPricePaise) {
                ss << "\"trigger_price_inr\":\"" << formatInrPaise(*o.triggerPricePaise) << "\",";
            } else {
                ss << "\"trigger_price_inr\":null,";
            }
            if (o.avgFillPricePaise) {
                ss << "\"avg_fill_price_inr\":\"" << formatInrPaise(*o.avgFillPricePaise) << "\",";
            } else {
                ss << "\"avg_fill_price_inr\":null,";
            }
            ss << "\"submitted_at\":" << o.submittedAt << ","
               << "\"updated_at\":" << o.updatedAt
               << "}";
        }
        ss << "]";
        res.set_content(ss.str(), "application/json");
    });

    // POST /api/v1/orders
    svr.Post("/api/v1/orders", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        SimpleJsonParser parser(req.body);
        auto symbol = parser.getString("symbol");
        auto sideStr = parser.getString("side");
        auto typeStr = parser.getString("order_type").value_or("MARKET");
        auto qtyOpt = parser.getInt64("quantity");
        auto limitPriceOpt = parser.getDouble("limit_price_inr");
        auto triggerPriceOpt = parser.getDouble("trigger_price_inr");
        auto idempotencyKey = parser.getString("idempotency_key").value_or("");

        if (!symbol || symbol->empty() || !sideStr || !qtyOpt || *qtyOpt <= 0) {
            res.status = 400;
            res.set_content(R"({"error":"bad_request","message":"Symbol, side, and positive quantity required"})", "application/json");
            return;
        }

        std::lock_guard<std::mutex> lock(app.getMutex());

        // Idempotency check
        if (!idempotencyKey.empty() && app.getOrderService().idempotencyKeyExists(app.getDb(), idempotencyKey)) {
            res.status = 409;
            res.set_content(R"({"error":"duplicate_order","message":"Order with this idempotency key already exists"})", "application/json");
            return;
        }

        auto* broker = app.getBroker();
        if (!broker) {
            res.status = 500;
            res.set_content(R"({"error":"server_error","message":"Broker not initialized"})", "application/json");
            return;
        }

        execution::OrderSide side = (*sideStr == "SELL") ? execution::OrderSide::Sell : execution::OrderSide::Buy;
        int qty = static_cast<int>(*qtyOpt);

        try {
            std::optional<execution::OrderReceipt> optReceipt;
            if (typeStr == "MARKET") {
                optReceipt = broker->placeMarketOrder(side, *symbol, qty);
            } else if (typeStr == "LIMIT") {
                double limitPrice = limitPriceOpt.value_or(0.0);
                if (limitPrice <= 0.0) {
                    res.status = 400;
                    res.set_content(R"({"error":"bad_request","message":"Valid limit_price_inr is required for LIMIT order"})", "application/json");
                    return;
                }
                optReceipt = broker->placeLimitOrder(side, *symbol, qty, limitPrice);
            } else if (typeStr == "STOP") {
                double stopPrice = triggerPriceOpt.value_or(0.0);
                if (stopPrice <= 0.0) {
                    res.status = 400;
                    res.set_content(R"({"error":"bad_request","message":"Valid trigger_price_inr is required for STOP order"})", "application/json");
                    return;
                }
                optReceipt = broker->placeStopOrder(side, *symbol, qty, stopPrice);
            } else if (typeStr == "STOP_LOSS") {
                double stopPrice = triggerPriceOpt.value_or(0.0);
                optReceipt = broker->placeStopLossOrder(*symbol, qty, stopPrice);
            } else if (typeStr == "TAKE_PROFIT") {
                double triggerPrice = triggerPriceOpt.value_or(0.0);
                optReceipt = broker->placeTakeProfitOrder(*symbol, qty, triggerPrice);
            } else if (typeStr == "STOP_LIMIT") {
                double stopPrice = triggerPriceOpt.value_or(0.0);
                double limitPrice = limitPriceOpt.value_or(0.0);
                optReceipt = broker->placeStopLimitOrder(side, *symbol, qty, stopPrice, limitPrice);
            } else {
                res.status = 400;
                res.set_content(R"({"error":"bad_request","message":"Unsupported order_type"})", "application/json");
                return;
            }

            const auto& receipt = *optReceipt;

            // Persist order and fills atomically in one transaction
            app.getOrderService().persistExecution(app.getDb(), app.getAccountId(), receipt,
                                                  app.getLedgerService(), app.getInstrumentService(),
                                                  idempotencyKey);

            std::ostringstream ss;
            ss << "{"
               << "\"status\":\"ok\","
               << "\"order_id\":\"" << receipt.order.id() << "\","
               << "\"order_status\":\"" << execution::orderStatusToString(receipt.order.status()) << "\","
               << "\"requested_qty\":" << receipt.order.quantity() << ","
               << "\"filled_qty\":" << receipt.filledQuantity() << ","
               << "\"remaining_qty\":" << receipt.order.remainingQuantity() << ","
               << "\"avg_fill_price_inr\":\"" << formatInrDouble(receipt.averagePrice()) << "\","
               << "\"fills_count\":" << receipt.fills.size()
               << "}";
            res.status = 201;
            res.set_content(ss.str(), "application/json");
        } catch (const execution::OrderRejectedError& e) {
            res.status = 400;
            res.set_content(std::string("{\"error\":\"order_rejected\",\"message\":\"") + escapeJsonString(e.what()) + "\"}",
                            "application/json");
        } catch (const std::exception& e) {
            // Failure during persistence: ensure in-memory portfolio remains consistent with durable DB state
            try {
                app.reloadPortfolio();
            } catch (...) {}
            res.status = 500;
            res.set_content(std::string("{\"error\":\"server_error\",\"message\":\"") + escapeJsonString(e.what()) + "\"}",
                            "application/json");
        }
    });

    // DELETE /api/v1/orders/{id}
    svr.Delete(R"(/api/v1/orders/(\d+))", [&app](const httplib::Request& req, httplib::Response& res) {
        auto user = auth::requireAuth(req, res, app.getDb(), app.getAuth());
        if (!user) return;

        std::string orderIdStr = req.matches[1];
        unsigned long long oid = 0;
        try {
            oid = std::stoull(orderIdStr);
        } catch (...) {
            res.status = 400;
            res.set_content(R"({"error":"bad_request","message":"Invalid order id"})", "application/json");
            return;
        }

        std::lock_guard<std::mutex> lock(app.getMutex());
        auto* broker = app.getBroker();
        if (!broker) {
            res.status = 500;
            res.set_content(R"({"error":"server_error","message":"Broker not initialized"})", "application/json");
            return;
        }

        bool cancelled = broker->cancelOrder(oid);
        if (cancelled) {
            app.getOrderService().updateOrderStatus(app.getDb(), orderIdStr, "CANCELLED", "User requested cancellation");
            res.set_content(std::string("{\"status\":\"ok\",\"message\":\"Order cancelled\",\"order_id\":\"") + orderIdStr + "\"}",
                            "application/json");
        } else {
            // Check if order exists in DB
            auto existing = app.getOrderService().getOrder(app.getDb(), app.getAccountId(), orderIdStr);
            if (!existing) {
                res.status = 404;
                res.set_content(R"({"error":"not_found","message":"Order not found"})", "application/json");
            } else {
                res.status = 400;
                res.set_content("{\"error\":\"bad_request\",\"message\":\"Order cannot be cancelled\"}",
                                "application/json");
            }
        }
    });
}

} // namespace marketsim::api::v1
