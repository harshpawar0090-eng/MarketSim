// backend/market_data/websocket_broadcaster.cpp
#include "websocket_broadcaster.h"
#include "../vendor/httplib/httplib.h"
#include "../api/json_utils.h"

#include <iomanip>
#include <sstream>

namespace marketsim::market_data {

WebSocketBroadcaster::WebSocketBroadcaster() = default;
WebSocketBroadcaster::~WebSocketBroadcaster() = default;

std::string WebSocketBroadcaster::formatQuoteJson(const NormalizedQuote& quote) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(2);
    ss << "{"
       << "\"type\":\"quote\","
       << "\"symbol\":\"" << quote.symbol << "\","
       << "\"exchange\":\"" << quote.exchange << "\","
       << "\"ltp\":" << quote.ltp << ","
       << "\"prevClose\":" << quote.prevClose << ","
       << "\"change\":" << quote.change() << ","
       << "\"percentChange\":" << quote.percentChange() << ","
       << "\"open\":" << quote.open << ","
       << "\"high\":" << quote.high << ","
       << "\"low\":" << quote.low << ","
       << "\"close\":" << (quote.close > 0.0 ? quote.close : quote.ltp) << ","
       << "\"bid\":" << quote.bid << ","
       << "\"ask\":" << quote.ask << ","
       << "\"volume\":" << quote.volume << ","
       << "\"turnover\":" << quote.turnover << ","
       << "\"timestamp\":" << quote.timestamp << ","
       << "\"isStale\":" << (quote.isStale ? "true" : "false")
       << "}";
    return ss.str();
}

std::string WebSocketBroadcaster::formatSessionJson(const std::string& stateStr, bool tradingAllowed, int64_t istEpoch) {
    std::ostringstream ss;
    ss << "{"
       << "\"type\":\"session\","
       << "\"state\":\"" << stateStr << "\","
       << "\"tradingAllowed\":" << (tradingAllowed ? "true" : "false") << ","
       << "\"istEpoch\":" << istEpoch
       << "}";
    return ss.str();
}

uint64_t WebSocketBroadcaster::registerClient(httplib::ws::WebSocket* ws) {
    std::lock_guard<std::mutex> lock(mtx_);
    uint64_t id = nextClientId_++;
    ClientRecord rec;
    rec.id = id;
    rec.ws = ws;
    clients_[id] = std::move(rec);
    return id;
}

void WebSocketBroadcaster::unregisterClient(uint64_t clientId) {
    std::lock_guard<std::mutex> lock(mtx_);
    clients_.erase(clientId);
}

void WebSocketBroadcaster::handleClientMessage(uint64_t clientId, const std::string& msg) {
    api::SimpleJsonParser parser(msg);
    auto optAction = parser.getString("action");
    if (!optAction) return;

    std::string action = *optAction;
    if (action == "ping") {
        std::lock_guard<std::mutex> lock(mtx_);
        auto it = clients_.find(clientId);
        if (it != clients_.end() && it->second.ws != nullptr) {
            it->second.ws->send("{\"type\":\"pong\"}");
        }
    } else if (action == "subscribe") {
        auto optSymbol = parser.getString("symbol");
        if (optSymbol) {
            subscribe(clientId, *optSymbol);
        }
    } else if (action == "unsubscribe") {
        auto optSymbol = parser.getString("symbol");
        if (optSymbol) {
            unsubscribe(clientId, *optSymbol);
        }
    }
}

void WebSocketBroadcaster::subscribe(uint64_t clientId, const std::string& symbol) {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = clients_.find(clientId);
    if (it != clients_.end()) {
        it->second.subscriptions.insert(symbol);
    }
}

void WebSocketBroadcaster::unsubscribe(uint64_t clientId, const std::string& symbol) {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = clients_.find(clientId);
    if (it != clients_.end()) {
        it->second.subscriptions.erase(symbol);
    }
}

void WebSocketBroadcaster::broadcastQuote(const NormalizedQuote& quote) {
    std::string payload = formatQuoteJson(quote);
    std::vector<httplib::ws::WebSocket*> toSend;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        for (const auto& [id, client] : clients_) {
            if (client.subscriptions.empty() || client.subscriptions.count(quote.symbol) > 0) {
                if (client.ws != nullptr) {
                    toSend.push_back(client.ws);
                }
            }
        }
    }

    for (auto* ws : toSend) {
        if (ws) {
            try {
                if (ws->send(payload)) {
                    totalFramesSent_++;
                }
            } catch (...) {}
        }
    }
}

void WebSocketBroadcaster::broadcastRaw(const std::string& message) {
    std::vector<httplib::ws::WebSocket*> toSend;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        for (const auto& [id, client] : clients_) {
            if (client.ws != nullptr) {
                toSend.push_back(client.ws);
            }
        }
    }

    for (auto* ws : toSend) {
        if (ws) {
            try {
                if (ws->send(message)) {
                    totalFramesSent_++;
                }
            } catch (...) {}
        }
    }
}

size_t WebSocketBroadcaster::clientCount() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return clients_.size();
}

uint64_t WebSocketBroadcaster::totalFramesSent() const {
    return totalFramesSent_.load();
}

} // namespace marketsim::market_data
