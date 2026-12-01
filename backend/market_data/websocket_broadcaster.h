#pragma once
// backend/market_data/websocket_broadcaster.h
//
// Thread-safe WebSocket broadcaster for real-time market data ticks.
// Tracks connected frontend WebSocket clients and routes normalized quotes
// to matching symbol subscriptions.

#include "market_data_provider.h"
#include <string>
#include <vector>
#include <set>
#include <map>
#include <mutex>
#include <atomic>
#include <functional>

namespace httplib::ws {
class WebSocket;
}

namespace marketsim::market_data {

class WebSocketBroadcaster {
public:
    WebSocketBroadcaster();
    ~WebSocketBroadcaster();

    /// Formats a NormalizedQuote as a standard JSON frame.
    static std::string formatQuoteJson(const NormalizedQuote& quote);

    /// Formats a session update as JSON.
    static std::string formatSessionJson(const std::string& stateStr, bool tradingAllowed, int64_t istEpoch);

    /// Registers a client connection. Returns unique clientId.
    uint64_t registerClient(httplib::ws::WebSocket* ws);

    /// Unregisters a client on disconnect.
    void unregisterClient(uint64_t clientId);

    /// Handles an incoming client message (JSON subscribe/unsubscribe/ping).
    void handleClientMessage(uint64_t clientId, const std::string& msg);

    /// Subscribes a client to a specific symbol (or symbols).
    void subscribe(uint64_t clientId, const std::string& symbol);
    void unsubscribe(uint64_t clientId, const std::string& symbol);

    /// Broadcasts quote to all interested active clients.
    void broadcastQuote(const NormalizedQuote& quote);

    /// Broadcasts raw JSON message to all connected clients.
    void broadcastRaw(const std::string& message);

    /// Number of active connected WebSocket clients.
    size_t clientCount() const;

    /// Total broadcast frames dispatched.
    uint64_t totalFramesSent() const;

private:
    struct ClientRecord {
        uint64_t id{0};
        httplib::ws::WebSocket* ws{nullptr};
        std::set<std::string> subscriptions; // Empty means subscribed to all symbols
    };

    mutable std::mutex mtx_;
    std::atomic<uint64_t> nextClientId_{1};
    std::map<uint64_t, ClientRecord> clients_;
    std::atomic<uint64_t> totalFramesSent_{0};
};

} // namespace marketsim::market_data
