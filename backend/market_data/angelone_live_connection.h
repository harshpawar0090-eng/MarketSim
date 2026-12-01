#pragma once
// backend/market_data/angelone_live_connection.h
//
// Angel One SmartAPI live connection: REST authentication + wss:// streaming.
//
// Flow:
//   1. Load credentials from environment variables (ANGELONE_API_KEY,
//      ANGELONE_CLIENT_CODE, ANGELONE_PIN, ANGELONE_TOTP_SECRET).
//   2. Generate RFC-6238 TOTP from TOTP secret.
//   3. POST to SmartAPI REST endpoint to obtain jwtToken, refreshToken, feedToken.
//   4. Open wss://smartapisocket.angelone.in/smart-stream with auth headers.
//   5. Subscribe to NSE instruments; parse binary LTP / Quote packets.
//   6. Emit NormalizedQuote via the parent AngelOneSmartAPIProvider callback.
//   7. Send heartbeat every 30 s; reconnect with exponential back-off on failure.
//
// Design:
//   - Runs entirely on its own background thread.
//   - Thread-safe: all public methods may be called from any thread.
//   - Credentials are NEVER logged, returned to clients, or stored in DB.
//   - In LIVE mode synthetic prices are NOT generated (enforced by AppState).
//
// Dependencies:
//   - cpp-httplib (vendor/httplib/httplib.h) compiled with CPPHTTPLIB_SSL_ENABLED
//   - OpenSSL 1.1 (libssl, libcrypto from MinGW Qt toolchain opt/)
//   - Windows BCrypt API (already linked via auth/crypto)

#include "market_data_provider.h"

#include <string>
#include <vector>
#include <set>
#include <map>
#include <atomic>
#include <mutex>
#include <thread>
#include <functional>
#include <cstdint>

namespace marketsim::market_data {

// ---------------------------------------------------------------------------
// Credential configuration — populated from env vars, never hardcoded.
// ---------------------------------------------------------------------------
struct AngelOneLiveCredentials {
    std::string apiKey;        // ANGELONE_API_KEY
    std::string clientCode;    // ANGELONE_CLIENT_CODE
    std::string pin;           // ANGELONE_PIN  (trading PIN / mpin)
    std::string totpSecret;    // ANGELONE_TOTP_SECRET  (base32-encoded TOTP seed)
};

// ---------------------------------------------------------------------------
// Token bundle retained in memory after a successful login.
// Never written to disk or logs.
// ---------------------------------------------------------------------------
struct AngelOneTokens {
    std::string jwtToken;
    std::string refreshToken;
    std::string feedToken;
};

// ---------------------------------------------------------------------------
// NSE/BSE instrument subscription entry
// ---------------------------------------------------------------------------
struct AngelOneSubscriptionEntry {
    std::string exchangeToken;   // e.g. "2885" for RELIANCE, "99926000" for NIFTY 50
    std::string symbol;          // e.g. "RELIANCE", "NIFTY 50"
    int exchangeType{1};         // 1 = NSE, 3 = BSE
    bool isIndex{false};
};

// ---------------------------------------------------------------------------
// RFC-6238 TOTP generator
// ---------------------------------------------------------------------------
namespace totp {

/// Decode a base32 string (RFC 4648, case-insensitive, no padding required).
/// Returns raw bytes.
std::vector<uint8_t> base32Decode(const std::string& encoded);

/// Compute HMAC-SHA1 of msg with key using Windows BCrypt.
std::vector<uint8_t> hmacSha1(const std::vector<uint8_t>& key,
                               const std::vector<uint8_t>& msg);

/// Generate a 6-digit RFC-6238 TOTP code.
/// @param base32Secret  Base-32 encoded TOTP seed (e.g. from Angel One QR code).
/// @param unixTime      Seconds since epoch (0 = use system clock).
std::string generateTotp(const std::string& base32Secret, int64_t unixTime = 0);

} // namespace totp

// ---------------------------------------------------------------------------
// Credential loader — reads from environment variables.
// ---------------------------------------------------------------------------
namespace env {

/// Load AngelOneLiveCredentials from environment.
/// Returns true if all four required variables are set and non-empty.
bool loadCredentials(AngelOneLiveCredentials& creds);

} // namespace env

// ---------------------------------------------------------------------------
// AngelOneLiveConnection
//
// Manages the entire lifecycle of a live Angel One SmartAPI connection.
// Designed to be owned by AngelOneSmartAPIProvider.
// ---------------------------------------------------------------------------
class AngelOneLiveConnection {
public:
    using QuoteCallback  = std::function<void(const NormalizedQuote&)>;
    using StatusCallback = std::function<void(ProviderStatus, const std::string&)>;

    AngelOneLiveConnection();
    ~AngelOneLiveConnection();

    // Non-copyable
    AngelOneLiveConnection(const AngelOneLiveConnection&) = delete;
    AngelOneLiveConnection& operator=(const AngelOneLiveConnection&) = delete;

    // -----------------------------------------------------------------------
    // Lifecycle
    // -----------------------------------------------------------------------

    /// Attempt authentication + WebSocket connection.
    /// Returns true immediately if credentials are valid and the WebSocket
    /// handshake succeeded.  Starts the reader thread.
    bool start(const AngelOneLiveCredentials& creds);

    /// Signal the reader thread to stop and wait for it to finish.
    void stop();

    bool isRunning() const;

    struct ConnectionTelemetry {
        bool workerRunning{false};
        bool authSucceeded{false};
        bool wsConnected{false};
        bool subscriptionsEstablished{false};
        int64_t lastHeartbeatEpoch{0};
    };

    ConnectionTelemetry getTelemetry() const;
    std::string getJwtToken() const;

    // -----------------------------------------------------------------------
    // Subscriptions
    // (May be called before or after start(); applied/reapplied after reconnect)
    // -----------------------------------------------------------------------

    /// Add instrument tokens to the subscription set.
    /// Uses NSE Cash Market (exchangeType = 1).
    void subscribe(const std::vector<AngelOneSubscriptionEntry>& entries);

    /// Remove instrument tokens from the subscription set.
    void unsubscribe(const std::vector<std::string>& exchangeTokens);

    // -----------------------------------------------------------------------
    // Callbacks (set before calling start())
    // -----------------------------------------------------------------------
    void setQuoteCallback(QuoteCallback cb);
    void setStatusCallback(StatusCallback cb);

    // -----------------------------------------------------------------------
    // REST authentication (public for testability)
    // -----------------------------------------------------------------------
    bool authenticate(const AngelOneLiveCredentials& creds, AngelOneTokens& tokens);

    /// Retrieve actual public IPv4 address using https://api.ipify.org at runtime.
    static std::string getPublicIP();

    /// Retrieve actual MAC address of the active network adapter.
    static std::string getActiveMacAddress();

    // -----------------------------------------------------------------------
    // Binary packet parsing (public for testability)
    // -----------------------------------------------------------------------

    /// Parse an Angel One SmartStream binary LTP packet (mode 1).
    /// Returns true and populates quote if the packet is valid.
    static bool parseLtpPacket(const uint8_t* data, size_t len, NormalizedQuote& quote);

    /// Parse an Angel One SmartStream binary Quote packet (mode 2).
    static bool parseQuotePacket(const uint8_t* data, size_t len, NormalizedQuote& quote);

    /// Map exchange token to symbol using the in-memory token→symbol map.
    std::string resolveSymbol(const std::string& exchangeToken) const;

    /// Return the list of currently subscribed exchange tokens.
    std::vector<std::string> getSubscribedTokens() const;

    /// Build a subscription JSON frame for the given entries grouped by exchangeType.
    static std::string buildSubscriptionJson(const std::vector<AngelOneSubscriptionEntry>& entries, int mode = 2);

    /// Build a subscription JSON frame for raw tokens (defaults to exchangeType 1 = NSE).
    static std::string buildSubscriptionJson(const std::vector<std::string>& tokens, int mode = 2);

private:
    // Thread worker: reader loop + heartbeat + reconnect.
    void runLoop(AngelOneLiveCredentials creds);

    // Build and send a SmartStream subscription JSON frame.
    bool sendSubscription(void* wsClient);

    // Emit to quote callback
    void emitQuote(const NormalizedQuote& q);
    void emitStatus(ProviderStatus st, const std::string& msg);

    // -----------------------------------------------------------------------
    // State
    // -----------------------------------------------------------------------
    mutable std::mutex mtx_;

    AngelOneTokens tokens_;                              // in-memory only
    QuoteCallback  quoteCallback_;
    StatusCallback statusCallback_;

    std::set<std::string>                              subscribedTokens_;
    std::map<std::string, AngelOneSubscriptionEntry>   tokenToEntry_;
    void*                                              activeWebSocket_{nullptr};

    std::atomic<bool> running_{false};
    std::atomic<bool> stopRequested_{false};
    std::atomic<bool> authSucceeded_{false};
    std::atomic<bool> wsConnected_{false};
    std::atomic<bool> subscriptionsEstablished_{false};
    std::atomic<int64_t> lastHeartbeatEpoch_{0};
    std::thread       workerThread_;

    // Reconnect back-off parameters
    static constexpr int kMaxReconnectAttempts = 10;
    static constexpr int kInitialBackoffMs     = 1000;
    static constexpr int kMaxBackoffMs         = 30000;
    static constexpr int kHeartbeatIntervalSec = 30;

    // SmartAPI endpoints (compile-time constants)
    static constexpr const char* kLoginUrl =
        "https://apiconnect.angelone.in/rest/auth/angelbroking/user/v1/loginByPassword";
    static constexpr const char* kFeedUrl  =
        "wss://smartapisocket.angelone.in/smart-stream";
};

} // namespace marketsim::market_data
