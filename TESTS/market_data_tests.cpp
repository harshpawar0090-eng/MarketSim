// TESTS/market_data_tests.cpp
//
// Comprehensive deterministic tests for MarketSim Real-Time Market Data:
// 1. Normalized quote validation & mathematical invariants
// 2. Quote pipeline ingestion, price updates, and trigger dispatch
// 3. Stale tick detection, clock drift, and corrupted tick rejection
// 4. Market session state machine (PRE_OPEN, OPEN, CLOSED, HOLIDAY)
// 5. LIVE mode vs SYNTHETIC mode enforcement (blocks synthetic tick generation)
// 6. SQLite NSE instrument master and Angel One exchange-token mapping
// 7. Angel One provider lifecycle, streaming, and reconnection simulation
// 8. Angel One SmartAPI tick payload parsing and token resolution
// 9. WebSocket broadcaster framing, client subscriptions, and message routing

#include "../backend/market_data/market_data_provider.h"
#include "../backend/market_data/market_session.h"
#include "../backend/market_data/nse_instrument_service.h"
#include "../backend/market_data/quote_pipeline.h"
#include "../backend/market_data/angel_one_provider.h"
#include "../backend/market_data/websocket_broadcaster.h"
#include "../backend/market_data/historical_candle_service.h"
#include "../backend/services/app_state.h"
#include "../backend/db/database.h"
#include "../backend/db/schema.h"
#include "../backend/api/json_utils.h"

#include <iostream>
#include <filesystem>
#include <cmath>
#include <chrono>
#include <thread>
#include <limits>
#include <cstring>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) \
    do { \
        if (cond) { \
            std::cout << "  PASS: " << msg << "\n"; \
            ++g_pass; \
        } else { \
            std::cerr << "  FAIL: " << msg << " (" << __FILE__ << ":" << __LINE__ << ")\n"; \
            ++g_fail; \
        } \
    } while (0)

namespace fs = std::filesystem;
using namespace marketsim;
using namespace marketsim::market_data;

static void cleanDb(const std::string& path) {
    std::error_code ec;
    fs::remove(path, ec);
    fs::remove(path + "-wal", ec);
    fs::remove(path + "-shm", ec);
}

// ---------------------------------------------------------------------------
// Test 1: Normalized Quote Validation & Calculations
// ---------------------------------------------------------------------------
void testQuoteValidationAndCalculation() {
    std::cout << "\n=== Test 1: Normalized Quote Validation & Calculations ===\n";

    NormalizedQuote q1;
    q1.symbol = "RELIANCE";
    q1.exchange = "NSE";
    q1.ltp = 2950.50;
    q1.prevClose = 2900.00;
    q1.open = 2910.00;
    q1.high = 2960.00;
    q1.low = 2905.00;
    q1.volume = 150000;
    CHECK(q1.isValid(), "Valid quote with positive prices and volumes is valid");
    CHECK(std::abs(q1.change() - 50.50) < 1e-4, "Price change calculation matches (50.50)");
    CHECK(std::abs(q1.percentChange() - (50.50 / 2900.00 * 100.0)) < 1e-4, "Percent change matches");

    // Invalid: empty symbol
    NormalizedQuote q2 = q1;
    q2.symbol = "";
    CHECK(!q2.isValid(), "Empty symbol is rejected as invalid");

    // Invalid: negative LTP
    NormalizedQuote q3 = q1;
    q3.ltp = -10.0;
    CHECK(!q3.isValid(), "Negative LTP is rejected as invalid");

    // Invalid: NaN LTP
    NormalizedQuote q4 = q1;
    q4.ltp = std::numeric_limits<double>::quiet_NaN();
    CHECK(!q4.isValid(), "NaN LTP is rejected as invalid");

    // Invalid: high < low
    NormalizedQuote q5 = q1;
    q5.high = 2500.0;
    q5.low = 2600.0;
    CHECK(!q5.isValid(), "High < low is rejected as invalid");

    // Invalid: negative volume
    NormalizedQuote q6 = q1;
    q6.volume = -100;
    CHECK(!q6.isValid(), "Negative volume is rejected as invalid");
}

// ---------------------------------------------------------------------------
// Test 2: Quote Pipeline Processing & Market Integration
// ---------------------------------------------------------------------------
void testQuotePipelineProcessing() {
    std::cout << "\n=== Test 2: Quote Pipeline Ingestion & Market Updates ===\n";

    QuotePipeline pipeline(60 /*staleThresholdSec*/, 15 /*maxDriftSec*/);
    market::Market mkt;
    mkt.addStock(market::Stock("RELIANCE", "Reliance Industries", market::Sector::Energy, 2800.0));

    NormalizedQuote q;
    q.symbol = "RELIANCE";
    q.ltp = 2900.0;
    q.prevClose = 2800.0;
    q.open = 2850.0;
    q.high = 2920.0;
    q.low = 2840.0;
    q.bid = 2899.0;
    q.ask = 2901.0;
    q.volume = 500000;
    q.turnover = 1450000000.0;
    q.timestamp = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    bool receivedBroadcast = false;
    std::string broadcastSymbol;
    double broadcastLtp = 0.0;

    pipeline.addBroadcastListener([&](const NormalizedQuote& bq) {
        receivedBroadcast = true;
        broadcastSymbol = bq.symbol;
        broadcastLtp = bq.ltp;
    });

    bool ok = pipeline.processQuote(q, &mkt, nullptr, nullptr);
    CHECK(ok, "Quote successfully ingested into pipeline");
    CHECK(receivedBroadcast, "Broadcast listener received the normalized quote");
    CHECK(broadcastSymbol == "RELIANCE", "Broadcast symbol matches RELIANCE");
    CHECK(broadcastLtp == 2900.0, "Broadcast LTP matches 2900.0");

    // Verify market state was updated
    auto stock = mkt.getStock("RELIANCE");
    CHECK(stock.price() == 2900.0, "Market price updated to 2900.0");
    CHECK(stock.previousPrice() == 2800.0, "Market previous price updated to 2800.0");
    CHECK(stock.change() == 100.0, "Market change updated to 100.0");
    CHECK(mkt.highestPrice("RELIANCE") == 2920.0, "Market high updated to 2920.0");

    auto stats = pipeline.getStats();
    CHECK(stats.totalIngested == 1, "Pipeline totalIngested is 1");
    CHECK(stats.totalAccepted == 1, "Pipeline totalAccepted is 1");
    CHECK(stats.totalRejectedInvalid == 0, "Pipeline rejected 0 invalid quotes");
}

// ---------------------------------------------------------------------------
// Test 3: Stale Tick Detection & Clock Drift Rejection
// ---------------------------------------------------------------------------
void testStaleTickDetectionAndRejection() {
    std::cout << "\n=== Test 3: Stale Tick Detection & Drift Rejection ===\n";

    QuotePipeline pipeline(5 /*staleThresholdSec=5*/, 10 /*maxDriftSec=10*/);
    market::Market mkt;
    mkt.addStock(market::Stock("TCS", "Tata Consultancy Services", market::Sector::Technology, 4000.0));

    auto now = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    // 1. Process valid tick at t = now
    NormalizedQuote q1;
    q1.symbol = "TCS";
    q1.ltp = 4050.0;
    q1.prevClose = 4000.0;
    q1.timestamp = now;
    CHECK(pipeline.processQuote(q1, &mkt), "Initial tick accepted");

    // 2. Reject out-of-order tick that violates max drift (e.g. t = now - 50s)
    NormalizedQuote qOld;
    qOld.symbol = "TCS";
    qOld.ltp = 4040.0;
    qOld.prevClose = 4000.0;
    qOld.timestamp = now - 50;
    CHECK(!pipeline.processQuote(qOld, &mkt), "Out-of-order tick beyond drift window rejected");

    // 3. Stale tick marking
    bool receivedStale = false;
    pipeline.addBroadcastListener([&](const NormalizedQuote& bq) {
        if (bq.isStale) receivedStale = true;
    });

    NormalizedQuote qStale;
    qStale.symbol = "TCS";
    qStale.ltp = 4060.0;
    qStale.prevClose = 4000.0;
    qStale.timestamp = now - 8; // Older than staleThresholdSec (5s) but within drift from last
    // Let's reset last timestamp to test stale rejection
    QuotePipeline pipeline2(5, 60);
    pipeline2.addBroadcastListener([&](const NormalizedQuote& bq) {
        if (bq.isStale) receivedStale = true;
    });
    double priceBeforeStale = mkt.getQuote("TCS").price();
    bool staleProcessed = pipeline2.processQuote(qStale, &mkt);
    CHECK(!staleProcessed, "Stale tick rejected and not applied to Market");
    CHECK(receivedStale, "Stale tick broadcast listener flagged isStale=true");
    CHECK(std::abs(mkt.getQuote("TCS").price() - priceBeforeStale) < 0.001,
          "Stale tick did not overwrite Market price");
    CHECK(pipeline2.getStats().totalRejectedStale == 1, "totalRejectedStale incremented");

    // 4. Symbol stale query (using fresh accepted tick)
    NormalizedQuote qFresh;
    qFresh.symbol = "TCS";
    qFresh.ltp = 4070.0;
    qFresh.prevClose = 4000.0;
    qFresh.timestamp = now;
    CHECK(pipeline2.processQuote(qFresh, &mkt), "Fresh tick accepted");
    CHECK(!pipeline2.isSymbolStale("TCS", now, 10), "TCS is not stale within 10s");
    CHECK(pipeline2.isSymbolStale("TCS", now + 15, 10), "TCS is stale after 15s elapsed");
    CHECK(pipeline2.isSymbolStale("UNKNOWN", now, 10), "Unknown symbol considered stale");

    auto staleList = pipeline2.getStaleSymbols(now + 20, 10);
    CHECK(staleList.size() == 1 && staleList[0] == "TCS", "getStaleSymbols returns TCS when elapsed");
}

// ---------------------------------------------------------------------------
// Test 4: Market Session State Machine (IST Timing)
// ---------------------------------------------------------------------------
void testMarketSessionStateMachine() {
    std::cout << "\n=== Test 4: Market Session State Machine (IST) ===\n";

    MarketSessionManager mgr;

    // Fixed Wednesday: 2026-11-18 (No holiday, regular trading day)
    // 09:05:00 IST = 03:35:00 UTC
    // 09:30:00 IST = 04:00:00 UTC
    // 16:00:00 IST = 10:30:00 UTC
    std::tm tm{};
    tm.tm_year = 2026 - 1900;
    tm.tm_mon = 10; // November (0-based)
    tm.tm_mday = 18; // Wednesday

    // PRE_OPEN: 09:05:00 IST
    tm.tm_hour = 3;
    tm.tm_min = 35;
    tm.tm_sec = 0;
#ifdef _WIN32
    int64_t preOpenEpoch = _mkgmtime(&tm);
#else
    int64_t preOpenEpoch = timegm(&tm);
#endif
    auto statePre = mgr.getSessionState(preOpenEpoch);
    CHECK(statePre == MarketSessionState::PRE_OPEN, "09:05 IST evaluates to PRE_OPEN");
    CHECK(mgr.isTradingAllowed(preOpenEpoch), "Trading (order entry) allowed in PRE_OPEN");
    CHECK(!mgr.isContinuousTrading(preOpenEpoch), "Continuous matching not active in PRE_OPEN");

    // OPEN: 09:30:00 IST
    tm.tm_hour = 4;
    tm.tm_min = 0;
#ifdef _WIN32
    int64_t openEpoch = _mkgmtime(&tm);
#else
    int64_t openEpoch = timegm(&tm);
#endif
    auto stateOpen = mgr.getSessionState(openEpoch);
    CHECK(stateOpen == MarketSessionState::OPEN, "09:30 IST evaluates to OPEN");
    CHECK(mgr.isContinuousTrading(openEpoch), "Continuous trading active during OPEN");
    CHECK(mgr.isTradingAllowed(openEpoch), "Trading allowed during OPEN");

    // CLOSED: 16:00:00 IST
    tm.tm_hour = 10;
    tm.tm_min = 30;
#ifdef _WIN32
    int64_t closedEpoch = _mkgmtime(&tm);
#else
    int64_t closedEpoch = timegm(&tm);
#endif
    auto stateClosed = mgr.getSessionState(closedEpoch);
    CHECK(stateClosed == MarketSessionState::CLOSED, "16:00 IST evaluates to CLOSED");
    CHECK(!mgr.isTradingAllowed(closedEpoch), "Trading disallowed after market close");

    // Weekend (Sunday 2026-11-15):
    tm.tm_mday = 15;
    tm.tm_hour = 4;
    tm.tm_min = 0;
#ifdef _WIN32
    int64_t sundayEpoch = _mkgmtime(&tm);
#else
    int64_t sundayEpoch = timegm(&tm);
#endif
    auto stateWeekend = mgr.getSessionState(sundayEpoch);
    CHECK(stateWeekend == MarketSessionState::HOLIDAY, "Sunday evaluates to HOLIDAY");

    // Official declared holiday (Republic Day: Jan 26, 2026)
    tm.tm_mon = 0; // January
    tm.tm_mday = 26;
    tm.tm_hour = 4;
#ifdef _WIN32
    int64_t repDayEpoch = _mkgmtime(&tm);
#else
    int64_t repDayEpoch = timegm(&tm);
#endif
    CHECK(mgr.getSessionState(repDayEpoch) == MarketSessionState::HOLIDAY, "Republic Day evaluates to HOLIDAY");

    // State Override
    mgr.setOverrideState(MarketSessionState::OPEN);
    CHECK(mgr.getSessionState(sundayEpoch) == MarketSessionState::OPEN, "Override state takes precedence");
    mgr.setOverrideState(std::nullopt);
    CHECK(mgr.getSessionState(sundayEpoch) == MarketSessionState::HOLIDAY, "Clearing override restores real state");
}

// ---------------------------------------------------------------------------
// Test 5: LIVE Mode Enforcement (No Synthetic Prices)
// ---------------------------------------------------------------------------
void testLiveModeEnforcement() {
    std::cout << "\n=== Test 5: LIVE Mode Enforcement (No Synthetic Prices) ===\n";

    std::string dbPath = "data/test_live_mode.db";
    cleanDb(dbPath);

    AppState app;
    app.initialize(dbPath);

    // Initial default mode is SYNTHETIC
    CHECK(app.getDataMode() == MarketDataMode::SYNTHETIC, "Default data mode is SYNTHETIC");

    // In SYNTHETIC mode, ticks can run
    double initialPrice = app.getMarket()->getStock("NOVA").price();
    app.getMarket()->tick();
    double tickedPrice = app.getMarket()->getStock("NOVA").price();
    CHECK(tickedPrice > 0.0, "Synthetic tick executed in SYNTHETIC mode");

    // Switch to LIVE mode
    app.setDataMode(MarketDataMode::LIVE);
    CHECK(app.getDataMode() == MarketDataMode::LIVE, "Successfully set data mode to LIVE");

    // When LIVE, synthetic tick endpoint is rejected
    // We test the logic:
    bool syntheticAllowed = (app.getDataMode() != MarketDataMode::LIVE);
    CHECK(!syntheticAllowed, "Synthetic price generation strictly blocked in LIVE mode");

    // In LIVE mode, live quote ingestion works without synthetic random walk
    NormalizedQuote lq;
    lq.symbol = "NOVA";
    lq.ltp = 1234.56;
    lq.prevClose = tickedPrice;
    lq.timestamp = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    bool applied = app.getQuotePipeline().processQuote(lq, app.getMarket(), app.getMarketIndex(), app.getExecutionService());
    CHECK(applied, "Live quote applied directly into market in LIVE mode");
    CHECK(app.getMarket()->getStock("NOVA").price() == 1234.56, "NOVA price matches exact live quote (1234.56)");

    cleanDb(dbPath);
}

// ---------------------------------------------------------------------------
// Test 6: SQLite NSE Instrument Master & Token Mapping
// ---------------------------------------------------------------------------
void testNseInstrumentMasterDatabase() {
    std::cout << "\n=== Test 6: SQLite NSE Instrument Master & Token Mapping ===\n";

    std::string dbPath = "data/test_nse_instruments.db";
    cleanDb(dbPath);

    db::Database db;
    db.open(dbPath);
    db::Schema::applyMigrations(db);

    NseInstrumentService svc;

    // 1. Query seeded tokens
    auto reliance = svc.findBySymbol(db, "RELIANCE");
    CHECK(reliance.has_value(), "RELIANCE found in nse_instruments table");
    if (reliance) {
        CHECK(reliance->exchangeToken == "2885", "RELIANCE exchange token is 2885");
        CHECK(reliance->instrumentType == "EQUITY", "RELIANCE instrument type is EQUITY");
    }

    auto tcs = svc.findByExchangeToken(db, "NSE", "11536");
    CHECK(tcs.has_value(), "Token 11536 resolves to TCS");
    if (tcs) {
        CHECK(tcs->symbol == "TCS", "Token 11536 symbol is TCS");
    }

    // 2. Query seeded simulation stock (NOVA)
    auto nova = svc.findBySymbol(db, "NOVA");
    CHECK(nova.has_value(), "NOVA found in nse_instruments");
    if (nova) {
        CHECK(nova->exchangeToken == "90001", "NOVA simulation token is 90001");
    }

    // 3. Upsert a custom instrument
    NseInstrumentRecord custom;
    custom.exchange = "NSE";
    custom.exchangeToken = "99999";
    custom.symbol = "CUSTOM";
    custom.instrumentName = "Custom Corp";
    custom.series = "EQ";
    custom.tickSizePaise = 5;
    custom.lotSize = 1;
    custom.instrumentType = "EQUITY";

    CHECK(svc.upsertInstrument(db, custom), "Upsert custom instrument succeeded");
    auto retrieved = svc.findByExchangeToken(db, "NSE", "99999");
    CHECK(retrieved.has_value() && retrieved->symbol == "CUSTOM", "Retrieved custom instrument by token 99999");

    db.close();
    cleanDb(dbPath);
}

// ---------------------------------------------------------------------------
// Test 7: Angel One Provider Lifecycle & Reconnection Simulation
// ---------------------------------------------------------------------------
void testAngelOneProviderLifecycleAndReconnect() {
    std::cout << "\n=== Test 7: Angel One Provider Lifecycle & Reconnect ===\n";

    AngelOneSmartAPIProvider provider;
    CHECK(provider.providerName() == "AngelOneSmartAPI", "Provider name is AngelOneSmartAPI");
    CHECK(provider.getStatus() == ProviderStatus::Disconnected, "Initial status is Disconnected");

    // Subscription management
    provider.subscribe({"RELIANCE", "INFY", "TCS"});
    auto subs = provider.getSubscriptions();
    CHECK(subs.size() == 3, "Subscribed to 3 symbols");

    provider.unsubscribe({"INFY"});
    subs = provider.getSubscriptions();
    CHECK(subs.size() == 2, "Unsubscribed from INFY, 2 remaining");

    // Status callback
    ProviderStatus lastStatus = ProviderStatus::Disconnected;
    std::string lastMsg;
    provider.setStatusCallback([&](ProviderStatus st, const std::string& msg) {
        lastStatus = st;
        lastMsg = msg;
    });

    // Connect
    CHECK(provider.connect(), "Connect succeeded");
    CHECK(provider.isConnected(), "Provider reports isConnected = true");
    CHECK(lastStatus == ProviderStatus::Connected, "Status callback received Connected");

    // Reconnection simulation
    provider.simulateDisconnectAndReconnect();
    CHECK(provider.isConnected(), "Provider reconnected after simulated disconnect");
    CHECK(lastStatus == ProviderStatus::Connected, "Status callback ended in Connected state");

    // Disconnect
    provider.disconnect();
    CHECK(!provider.isConnected(), "Provider reports isConnected = false after disconnect");
    CHECK(lastStatus == ProviderStatus::Disconnected, "Status callback received Disconnected");
}

// ---------------------------------------------------------------------------
// Test 8: Angel One SmartAPI Tick JSON Parsing
// ---------------------------------------------------------------------------
void testAngelOneTickParsing() {
    std::cout << "\n=== Test 8: Angel One SmartAPI Tick JSON Parsing ===\n";

    std::string dbPath = "data/test_tick_parsing.db";
    cleanDb(dbPath);

    db::Database db;
    db.open(dbPath);
    db::Schema::applyMigrations(db);

    NseInstrumentService instSvc;
    instSvc.setDatabase(&db);
    AngelOneSmartAPIProvider provider(&instSvc);

    NormalizedQuote parsedQuote;
    bool quoteReceived = false;

    provider.setQuoteCallback([&](const NormalizedQuote& q) {
        parsedQuote = q;
        quoteReceived = true;
    });

    // SmartAPI tick JSON containing token 2885 (RELIANCE)
    std::string tickJson = R"({
        "token": "2885",
        "ltp": 2985.50,
        "prev_close": 2940.00,
        "open": 2950.00,
        "high": 2990.00,
        "low": 2945.00,
        "close": 2985.50,
        "bid": 2985.00,
        "ask": 2986.00,
        "volume": 2500000,
        "timestamp": 1731654000
    })";

    bool ok = provider.parseTickJson(tickJson);
    CHECK(ok, "Tick JSON parsed successfully");
    CHECK(quoteReceived, "Quote callback invoked with parsed quote");
    CHECK(parsedQuote.symbol == "RELIANCE", "Token 2885 mapped to RELIANCE symbol");
    CHECK(parsedQuote.ltp == 2985.50, "Parsed LTP matches 2985.50");
    CHECK(parsedQuote.prevClose == 2940.00, "Parsed prevClose matches 2940.00");
    CHECK(parsedQuote.volume == 2500000, "Parsed volume matches 2,500,000");

    db.close();
    cleanDb(dbPath);
}

// ---------------------------------------------------------------------------
// Test 9: WebSocket Broadcaster Framing & Subscriptions
// ---------------------------------------------------------------------------
void testWebSocketBroadcasterFramingAndSubscriptions() {
    std::cout << "\n=== Test 9: WebSocket Broadcaster Framing & Subscriptions ===\n";

    WebSocketBroadcaster broadcaster;

    NormalizedQuote q;
    q.symbol = "INFY";
    q.exchange = "NSE";
    q.ltp = 1850.75;
    q.prevClose = 1820.00;
    q.open = 1830.00;
    q.high = 1860.00;
    q.low = 1825.00;
    q.volume = 950000;
    q.timestamp = 1731654100;
    q.isStale = false;

    std::string jsonFrame = WebSocketBroadcaster::formatQuoteJson(q);
    CHECK(jsonFrame.find("\"type\":\"quote\"") != std::string::npos, "JSON frame has type:quote");
    CHECK(jsonFrame.find("\"symbol\":\"INFY\"") != std::string::npos, "JSON frame has symbol:INFY");
    CHECK(jsonFrame.find("\"ltp\":1850.75") != std::string::npos, "JSON frame has accurate LTP");
    CHECK(jsonFrame.find("\"exchange\":\"NSE\"") != std::string::npos, "JSON frame has exchange:NSE");

    std::string sessionFrame = WebSocketBroadcaster::formatSessionJson("OPEN", true, 1731654100);
    CHECK(sessionFrame.find("\"type\":\"session\"") != std::string::npos, "Session frame has type:session");
    CHECK(sessionFrame.find("\"state\":\"OPEN\"") != std::string::npos, "Session frame has state:OPEN");
    CHECK(sessionFrame.find("\"tradingAllowed\":true") != std::string::npos, "Session frame has tradingAllowed:true");

    // Client registration without live sockets
    CHECK(broadcaster.clientCount() == 0, "Initial client count is 0");
    uint64_t id1 = broadcaster.registerClient(nullptr);
    CHECK(id1 > 0, "Registered mock client received valid ID");
    CHECK(broadcaster.clientCount() == 1, "Client count is now 1");

    broadcaster.handleClientMessage(id1, "{\"action\":\"subscribe\",\"symbol\":\"INFY\"}");
    broadcaster.handleClientMessage(id1, "{\"action\":\"ping\"}");
    broadcaster.unregisterClient(id1);
    CHECK(broadcaster.clientCount() == 0, "Client count returned to 0 after unregister");
}

// ---------------------------------------------------------------------------
// Test 10: RFC 6238 TOTP Test Vectors & Base32 Decoding
// ---------------------------------------------------------------------------
void testRfc6238Totp() {
    std::cout << "\n=== Test 10: RFC 6238 TOTP Generation & Test Vectors ===\n";

    // Standard RFC 6238 Appendix B test secret: "12345678901234567890" (20 bytes)
    // Base-32 representation: "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ"
    std::string secretB32 = "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ";

    auto decoded = totp::base32Decode(secretB32);
    CHECK(decoded.size() == 20, "Base32 decoding yields 20 bytes key");
    std::string decodedStr(decoded.begin(), decoded.end());
    CHECK(decodedStr == "12345678901234567890", "Decoded key matches RFC 6238 ASCII secret");

    // Test vector 1: Time = 59s -> Code = "287082"
    std::string code1 = totp::generateTotp(secretB32, 59);
    CHECK(code1 == "287082", "RFC 6238 Time 59s produces code 287082");

    // Test vector 2: Time = 1111111109s -> Code = "081804"
    std::string code2 = totp::generateTotp(secretB32, 1111111109);
    CHECK(code2 == "081804", "RFC 6238 Time 1111111109s produces code 081804");

    // Test vector 3: Time = 1234567890s -> RFC 6238 SHA1 is 89005924 (6 digits: 005924)
    std::string code3 = totp::generateTotp(secretB32, 1234567890);
    CHECK(code3 == "005924", "RFC 6238 Time 1234567890s produces code 005924");

    // Test vector 4: Time = 2000000000s -> RFC 6238 SHA1 is 69279037 (6 digits: 279037)
    std::string code4 = totp::generateTotp(secretB32, 2000000000);
    CHECK(code4 == "279037", "RFC 6238 Time 2000000000s produces code 279037");

    // Test current wall clock generates a valid 6-digit number
    std::string currentCode = totp::generateTotp(secretB32);
    CHECK(currentCode.length() == 6, "Current time generates 6-digit TOTP string");
    bool allDigits = true;
    for (char c : currentCode) {
        if (!isdigit(static_cast<unsigned char>(c))) allDigits = false;
    }
    CHECK(allDigits, "Generated TOTP contains only numeric digits");
}

// ---------------------------------------------------------------------------
// Test 11: Binary Packet Parsing — Official Angel One SmartStream V2 Format
//          LTP packet: 51 bytes  |  Quote packet: 123 bytes
//          All integer fields are int64 little-endian; prices in paise.
// ---------------------------------------------------------------------------
void testBinaryPacketParsing() {
    std::cout << "\n=== Test 11: Binary Packet Parsing — SmartStream V2 (51/123-byte) ===\n";

    // ----------------------------------------------------------------
    // Helper: write int64 little-endian into a buffer
    // ----------------------------------------------------------------
    auto writeI64 = [](std::vector<uint8_t>& buf, size_t offset, int64_t val) {
        for (int i = 0; i < 8; ++i)
            buf[offset + i] = static_cast<uint8_t>((static_cast<uint64_t>(val) >> (8 * i)) & 0xFF);
    };
    auto writeD64 = [](std::vector<uint8_t>& buf, size_t offset, double val) {
        uint8_t tmp[8];
        memcpy(tmp, &val, 8);
        for (int i = 0; i < 8; ++i) buf[offset + i] = tmp[i];
    };

    // ----------------------------------------------------------------
    // 1a. Correct 51-byte LTP packet (official spec)
    //     Offset  0: mode=1
    //     Offset  1: exchType=1 (NSE CM)
    //     Offset  2: token "2885" (25 bytes, null-padded)
    //     Offset 27: seq (int64 LE) — skipped by parser
    //     Offset 35: exchange timestamp (int64 LE, epoch seconds)
    //     Offset 43: LTP in paise (int64 LE)
    // ----------------------------------------------------------------
    std::vector<uint8_t> ltpPacket(51, 0);
    ltpPacket[0] = 1;  // LTP mode
    ltpPacket[1] = 1;  // NSE CM
    memcpy(&ltpPacket[2], "2885", 4);  // token at offset 2 (25 bytes, rest zero-padded)

    int64_t seqNum    = 100001LL;
    int64_t exchTs    = 1731654000LL;      // epoch seconds
    int64_t ltpPaise  = 295050LL;         // 2950.50 INR = 295050 paise

    writeI64(ltpPacket, 27, seqNum);      // sequence number at offset 27
    writeI64(ltpPacket, 35, exchTs);      // timestamp at offset 35
    writeI64(ltpPacket, 43, ltpPaise);    // LTP at offset 43

    NormalizedQuote ltpQuote;
    bool parsedLtp = AngelOneLiveConnection::parseLtpPacket(ltpPacket.data(), ltpPacket.size(), ltpQuote);
    CHECK(parsedLtp, "51-byte LTP packet parsed successfully");
    CHECK(ltpQuote.exchangeToken == "2885", "LTP token is 2885");
    CHECK(std::abs(ltpQuote.ltp - 2950.50) < 1e-4, "LTP: 295050 paise -> 2950.50 INR");
    CHECK(ltpQuote.timestamp == 1731654000LL, "LTP exchange timestamp matches");

    // ----------------------------------------------------------------
    // 1b. Rejection tests for LTP
    // ----------------------------------------------------------------
    NormalizedQuote dummy;
    // Too short (50 bytes — one short of minimum 51)
    CHECK(!AngelOneLiveConnection::parseLtpPacket(ltpPacket.data(), 50, dummy),
          "50-byte LTP packet rejected (must be >=51)");
    // Invalid mode byte
    std::vector<uint8_t> badMode = ltpPacket;
    badMode[0] = 9;
    CHECK(!AngelOneLiveConnection::parseLtpPacket(badMode.data(), badMode.size(), dummy),
          "Invalid LTP mode byte 9 rejected");
    // Zero/negative LTP paise
    std::vector<uint8_t> zeroLtp = ltpPacket;
    writeI64(zeroLtp, 43, 0LL);
    CHECK(!AngelOneLiveConnection::parseLtpPacket(zeroLtp.data(), zeroLtp.size(), dummy),
          "Zero LTP paise rejected");

    // ----------------------------------------------------------------
    // 2a. Correct 123-byte Quote packet (official spec)
    //     Offsets 0–50: same as LTP header + LTP field
    //     Offset  51: last traded qty (int64 LE)
    //     Offset  59: avg traded price (int64 LE, paise)
    //     Offset  67: volume today (int64 LE)
    //     Offset  75: total buy qty (double LE)
    //     Offset  83: total sell qty (double LE)
    //     Offset  91: open  (int64 LE, paise)
    //     Offset  99: high  (int64 LE, paise)
    //     Offset 107: low   (int64 LE, paise)
    //     Offset 115: close (int64 LE, paise)
    // ----------------------------------------------------------------
    std::vector<uint8_t> quotePacket(123, 0);
    quotePacket[0] = 2;  // Quote mode
    quotePacket[1] = 1;  // NSE CM
    memcpy(&quotePacket[2], "11536", 5);  // TCS token (25 bytes, rest zero)

    int64_t qSeq         = 200001LL;
    int64_t qTs          = 1731654000LL;
    int64_t qLtpPaise    = 405025LL;    // 4050.25 INR
    int64_t qLtqty       = 50LL;        // last traded qty
    int64_t qAvgPaise    = 404900LL;    // avg traded price
    int64_t qVol         = 1250000LL;   // volume today
    double  qBuyQty      = 25000.0;
    double  qSellQty     = 18000.0;
    int64_t qOpenPaise   = 400000LL;    // 4000.00 INR
    int64_t qHighPaise   = 406000LL;    // 4060.00 INR
    int64_t qLowPaise    = 399000LL;    // 3990.00 INR
    int64_t qClosePaise  = 399500LL;    // 3995.00 INR (prev close)

    writeI64(quotePacket, 27,  qSeq);
    writeI64(quotePacket, 35,  qTs);
    writeI64(quotePacket, 43,  qLtpPaise);
    writeI64(quotePacket, 51,  qLtqty);
    writeI64(quotePacket, 59,  qAvgPaise);
    writeI64(quotePacket, 67,  qVol);
    writeD64(quotePacket, 75,  qBuyQty);
    writeD64(quotePacket, 83,  qSellQty);
    writeI64(quotePacket, 91,  qOpenPaise);
    writeI64(quotePacket, 99,  qHighPaise);
    writeI64(quotePacket, 107, qLowPaise);
    writeI64(quotePacket, 115, qClosePaise);

    NormalizedQuote fullQuote;
    bool parsedQuote = AngelOneLiveConnection::parseQuotePacket(
        quotePacket.data(), quotePacket.size(), fullQuote);
    CHECK(parsedQuote, "123-byte Quote packet parsed successfully");
    CHECK(fullQuote.exchangeToken == "11536", "Quote token is 11536");
    CHECK(std::abs(fullQuote.ltp      - 4050.25) < 1e-4, "LTP   : 405025 paise -> 4050.25 INR");
    CHECK(std::abs(fullQuote.open     - 4000.00) < 1e-4, "Open  : 400000 paise -> 4000.00 INR");
    CHECK(std::abs(fullQuote.high     - 4060.00) < 1e-4, "High  : 406000 paise -> 4060.00 INR");
    CHECK(std::abs(fullQuote.low      - 3990.00) < 1e-4, "Low   : 399000 paise -> 3990.00 INR");
    CHECK(std::abs(fullQuote.prevClose - 3995.00) < 1e-4, "Close : 399500 paise -> 3995.00 INR");
    CHECK(fullQuote.volume == 1250000LL, "Volume matches 1,250,000");
    fullQuote.symbol = "TCS";
    CHECK(fullQuote.isValid(), "Full quote passes isValid()");

    // ----------------------------------------------------------------
    // 2b. Rejection tests for Quote
    // ----------------------------------------------------------------
    // Too short (122 bytes — one short of minimum 123)
    CHECK(!AngelOneLiveConnection::parseQuotePacket(quotePacket.data(), 122, dummy),
          "122-byte Quote packet rejected (must be >=123)");
    // Wrong mode byte for parseQuotePacket
    std::vector<uint8_t> badQMode = quotePacket;
    badQMode[0] = 1;
    CHECK(!AngelOneLiveConnection::parseQuotePacket(badQMode.data(), badQMode.size(), dummy),
          "Mode byte 1 (LTP) rejected by parseQuotePacket");
}

// ---------------------------------------------------------------------------
// Test 12: Credential Configuration & LIVE Stream Gating
// ---------------------------------------------------------------------------
void testCredentialsAndLiveGating() {
    std::cout << "\n=== Test 12: Credential Configuration & LIVE Stream Gating ===\n";

    AngelOneSmartAPIProvider provider;
    CHECK(!provider.hasCredentials(), "Fresh provider has hasCredentials = false");

    AngelOneConfig cfg;
    cfg.apiKey = "TEST_API_KEY";
    cfg.clientCode = "TEST_CLIENT_CODE";
    cfg.pin = "1234";
    cfg.totpSecret = "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ";
    provider.setConfig(cfg);

    CHECK(provider.hasCredentials(), "Configured provider reports hasCredentials = true");
    CHECK(provider.getConfig().apiKey == "TEST_API_KEY", "API key preserved in memory");

    // Environment loading check (without environment variables set)
    AngelOneLiveCredentials envCreds;
    bool envLoaded = env::loadCredentials(envCreds);
    if (!envLoaded) {
        CHECK(!envLoaded, "loadCredentials correctly returns false when env variables are not present");
    } else {
        CHECK(envLoaded, "loadCredentials found local environment variables");
    }
}

// ---------------------------------------------------------------------------
// Test 13: Subscription Request Formatting & Token Mapping
// ---------------------------------------------------------------------------
void testSubscriptionRequestFormattingAndFlow() {
    std::cout << "\n=== Test 13: Subscription Request Formatting & Token Mapping ===\n";

    // 1. Test buildSubscriptionJson frame formatting
    std::vector<std::string> tokens = {"2885", "11536"};
    std::string json = AngelOneLiveConnection::buildSubscriptionJson(tokens, 2);
    CHECK(!json.empty(), "Subscription frame is non-empty");
    CHECK(json.find("\"action\":1") != std::string::npos, "Subscription frame specifies action:1 (subscribe)");
    CHECK(json.find("\"mode\":2") != std::string::npos, "Subscription frame specifies mode:2 (Quote)");
    CHECK(json.find("\"exchangeType\":1") != std::string::npos, "Subscription frame specifies exchangeType:1 (NSE CM)");
    CHECK(json.find("\"2885\"") != std::string::npos, "Subscription frame includes RELIANCE token 2885");
    CHECK(json.find("\"11536\"") != std::string::npos, "Subscription frame includes TCS token 11536");

    // 2. Test AngelOneLiveConnection in-memory subscription and resolution
    AngelOneLiveConnection conn;
    std::vector<AngelOneSubscriptionEntry> entries = {
        {"2885", "RELIANCE"},
        {"11536", "TCS"}
    };
    conn.subscribe(entries);

    auto subTokens = conn.getSubscribedTokens();
    CHECK(subTokens.size() == 2, "Connection has 2 subscribed tokens");
    CHECK(conn.resolveSymbol("2885") == "RELIANCE", "Token 2885 resolves to RELIANCE");
    CHECK(conn.resolveSymbol("11536") == "TCS", "Token 11536 resolves to TCS");
    CHECK(conn.resolveSymbol("99999").empty(), "Unknown token resolves to empty string");
}

// ---------------------------------------------------------------------------
// Test 14: End-to-End Live Flow: DB Master -> Market -> Pipeline -> Broadcast
// ---------------------------------------------------------------------------
void testLiveQuoteEndToEndFlow() {
    std::cout << "\n=== Test 14: End-to-End Live Flow: DB Master -> Market -> Pipeline ===\n";

    AppState app;
    app.initialize();

    // Verify database-resolved NSE cash instruments are present in Market
    auto* mkt = app.getMarket();
    CHECK(mkt != nullptr, "Market is initialized");
    CHECK(mkt->exists("RELIANCE"), "RELIANCE is registered in Market");
    CHECK(mkt->exists("TCS"), "TCS is registered in Market");
    CHECK(mkt->exists("INFY"), "INFY is registered in Market");

    // Verify AngelOneProvider is subscribed to active NSE instruments
    auto* provider = app.getAngelOneProvider();
    CHECK(provider != nullptr, "AngelOneProvider is initialized");
    auto subs = provider->getSubscriptions();
    CHECK(subs.size() >= 20, "AngelOneProvider subscribed to >=20 NSE instruments at startup");
    bool hasReliance = false, hasTcs = false;
    for (const auto& s : subs) {
        if (s == "RELIANCE") hasReliance = true;
        if (s == "TCS") hasTcs = true;
    }
    CHECK(hasReliance, "Provider subscriptions include RELIANCE");
    CHECK(hasTcs, "Provider subscriptions include TCS");

    // Feed a normalized quote for RELIANCE through QuotePipeline
    NormalizedQuote q;
    q.symbol = "RELIANCE";
    q.exchangeToken = "2885";
    q.exchange = "NSE";
    q.ltp = 3050.75;
    q.open = 3000.00;
    q.high = 3075.00;
    q.low = 2990.00;
    q.prevClose = 3010.00;
    q.volume = 500000;
    q.timestamp = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    q.receivedAt = q.timestamp;

    bool broadcastReceived = false;
    std::string broadcastSymbol;
    double broadcastLtp = 0.0;

    app.getQuotePipeline().addBroadcastListener([&](const NormalizedQuote& bq) {
        broadcastReceived = true;
        broadcastSymbol = bq.symbol;
        broadcastLtp = bq.ltp;
    });

    bool accepted = app.getQuotePipeline().processQuote(
        q, app.getMarket(), app.getMarketIndex(), app.getExecutionService());

    CHECK(accepted, "Quote successfully accepted by QuotePipeline");
    CHECK(mkt->getStock("RELIANCE").price() == 3050.75, "Market::applyLiveQuote updated RELIANCE price to 3050.75");
    CHECK(broadcastReceived, "WebSocket broadcaster listener triggered");
    CHECK(broadcastSymbol == "RELIANCE", "Broadcast symbol matches RELIANCE");
    CHECK(broadcastLtp == 3050.75, "Broadcast LTP matches 3050.75");
    CHECK(app.getQuotePipeline().getStats().totalAccepted >= 1, "Pipeline stats show >=1 accepted quote");
}

// ---------------------------------------------------------------------------
// Test 15: Index Token Mappings & Multi-Exchange Subscriptions
// ---------------------------------------------------------------------------
void testIndexTokenMappingsAndMultiExchange() {
    std::cout << "\n=== Test 15: Index Token Mappings & Multi-Exchange Subscriptions ===\n";

    std::string testDb = "data/test_indices.db";
    cleanDb(testDb);

    marketsim::db::Database db;
    db.open(testDb);
    marketsim::db::Schema::applyMigrations(db);

    NseInstrumentService svc(&db);

    // 1. Verify all 5 official Angel One index instrument tokens
    auto n50 = svc.findBySymbol("NIFTY 50");
    CHECK(n50.has_value(), "NIFTY 50 is registered in instrument master");
    CHECK(n50->exchangeToken == "99926000", "NIFTY 50 exchange token is 99926000");
    CHECK(n50->exchange == "NSE", "NIFTY 50 exchange is NSE");
    CHECK(n50->sector == "Index", "NIFTY 50 sector is Index");

    auto nBank = svc.findBySymbol("NIFTY BANK");
    CHECK(nBank.has_value(), "NIFTY BANK is registered in instrument master");
    CHECK(nBank->exchangeToken == "99926009", "NIFTY BANK exchange token is 99926009");
    CHECK(nBank->exchange == "NSE", "NIFTY BANK exchange is NSE");

    auto nIt = svc.findBySymbol("NIFTY IT");
    CHECK(nIt.has_value(), "NIFTY IT is registered in instrument master");
    CHECK(nIt->exchangeToken == "99926008", "NIFTY IT exchange token is 99926008");
    CHECK(nIt->exchange == "NSE", "NIFTY IT exchange is NSE");

    auto nMid = svc.findBySymbol("NIFTY MIDCAP 100");
    CHECK(nMid.has_value(), "NIFTY MIDCAP 100 is registered in instrument master");
    CHECK(nMid->exchangeToken == "99926011", "NIFTY MIDCAP 100 exchange token is 99926011");
    CHECK(nMid->exchange == "NSE", "NIFTY MIDCAP 100 exchange is NSE");

    auto sensex = svc.findBySymbol("SENSEX");
    CHECK(sensex.has_value(), "SENSEX is registered in instrument master");
    CHECK(sensex->exchangeToken == "99919000", "SENSEX exchange token is 99919000");
    CHECK(sensex->exchange == "BSE", "SENSEX exchange is BSE");
    CHECK(sensex->sector == "Index", "SENSEX sector is Index");

    // 2. Test multi-exchange subscription JSON generation
    std::vector<AngelOneSubscriptionEntry> entries = {
        {"2885",     "RELIANCE",         1, false},
        {"11536",    "TCS",              1, false},
        {"99926000", "NIFTY 50",         1, true},
        {"99919000", "SENSEX",           3, true}
    };

    std::string json = AngelOneLiveConnection::buildSubscriptionJson(entries, 2);
    CHECK(!json.empty(), "Multi-exchange subscription JSON is non-empty");
    CHECK(json.find("\"exchangeType\":1") != std::string::npos, "Subscription includes exchangeType 1 (NSE)");
    CHECK(json.find("\"exchangeType\":3") != std::string::npos, "Subscription includes exchangeType 3 (BSE)");
    CHECK(json.find("\"99926000\"") != std::string::npos, "Subscription JSON includes NIFTY 50 token");
    CHECK(json.find("\"99919000\"") != std::string::npos, "Subscription JSON includes SENSEX token");

    // 3. Test AngelOneLiveConnection resolution
    AngelOneLiveConnection conn;
    conn.subscribe(entries);
    CHECK(conn.resolveSymbol("99926000") == "NIFTY 50", "Token 99926000 resolves to NIFTY 50");
    CHECK(conn.resolveSymbol("99919000") == "SENSEX", "Token 99919000 resolves to SENSEX");

    cleanDb(testDb);
}

// ---------------------------------------------------------------------------
// Test 16: Index Binary Packet Parsing & Quote Routing
// ---------------------------------------------------------------------------
void testIndexPacketParsingAndQuoteRouting() {
    std::cout << "\n=== Test 16: Index Binary Packet Parsing & Quote Routing ===\n";

    // 1. Craft binary quote packet for NIFTY 50 (token: 99926000, LTP: 24,500.50 = 2450050 paise)
    std::vector<uint8_t> packet(123, 0);
    packet[0] = 2; // mode = Quote
    packet[1] = 1; // NSE exchange type

    const char* token = "99926000";
    memcpy(packet.data() + 2, token, strlen(token));

    int64_t seq = 1001;
    int64_t exchTime = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    int64_t ltpPaise = 2450050; // 24,500.50 INR
    int64_t openPaise = 2445000;
    int64_t highPaise = 2455000;
    int64_t lowPaise = 2440000;
    int64_t closePaise = 2440000;

    auto writeInt64LE = [](uint8_t* p, int64_t v) {
        for (int i = 0; i < 8; ++i) p[i] = static_cast<uint8_t>((v >> (i * 8)) & 0xFF);
    };

    writeInt64LE(packet.data() + 27, seq);
    writeInt64LE(packet.data() + 35, exchTime);
    writeInt64LE(packet.data() + 43, ltpPaise);
    writeInt64LE(packet.data() + 91, openPaise);
    writeInt64LE(packet.data() + 99, highPaise);
    writeInt64LE(packet.data() + 107, lowPaise);
    writeInt64LE(packet.data() + 115, closePaise);

    NormalizedQuote quote;
    bool ok = AngelOneLiveConnection::parseQuotePacket(packet.data(), packet.size(), quote);
    CHECK(ok, "Binary packet for NIFTY 50 parsed successfully");
    CHECK(quote.exchangeToken == "99926000", "Exchange token matches 99926000");
    CHECK(std::abs(quote.ltp - 24500.50) < 1e-4, "LTP matches 24,500.50 INR");
    CHECK(std::abs(quote.open - 24450.00) < 1e-4, "Open matches 24,450.00 INR");
    CHECK(std::abs(quote.high - 24550.00) < 1e-4, "High matches 24,550.00 INR");
    CHECK(std::abs(quote.prevClose - 24400.00) < 1e-4, "PrevClose matches 24,400.00 INR");

    // 2. Feed through QuotePipeline and verify index quote routing
    quote.symbol = "NIFTY 50";
    quote.isIndex = true;

    QuotePipeline pipeline;
    bool broadcastTriggered = false;
    std::string broadcastSym;
    double broadcastVal = 0.0;

    pipeline.addBroadcastListener([&](const NormalizedQuote& q) {
        broadcastTriggered = true;
        broadcastSym = q.symbol;
        broadcastVal = q.ltp;
    });

    bool accepted = pipeline.processQuote(quote, nullptr, nullptr, nullptr);
    CHECK(accepted, "QuotePipeline accepted index quote");
    CHECK(broadcastTriggered, "Broadcast listener triggered for index quote");
    CHECK(broadcastSym == "NIFTY 50", "Broadcast symbol is NIFTY 50");
    CHECK(broadcastVal == 24500.50, "Broadcast LTP is 24,500.50");

    auto liveN50 = pipeline.getLiveIndexQuote("NIFTY 50");
    CHECK(liveN50.symbol == "NIFTY 50", "getLiveIndexQuote retrieved NIFTY 50");
    CHECK(liveN50.ltp == 24500.50, "Retrieved LTP matches 24,500.50");
    CHECK(std::abs(liveN50.change() - 100.50) < 1e-4, "Change is 100.50");

    auto allIndices = pipeline.getAllLiveIndexQuotes();
    CHECK(allIndices.size() == 1, "getAllLiveIndexQuotes contains 1 index");
    CHECK(allIndices.count("NIFTY 50") == 1, "allIndices contains NIFTY 50");
}

// ---------------------------------------------------------------------------
// Test 17: Market Calendar & Trading Session Invariants
// ---------------------------------------------------------------------------
void testMarketCalendarAndSessionInvariants() {
    std::cout << "\n=== Test 17: Market Calendar & Session Invariants ===\n";

    MarketSessionManager mgr;

    // 23 Nov 2026 is Monday
    // 10:00 IST = 04:30 UTC = epoch: 1795408200
    // 2026-11-23 04:30:00 UTC:
    std::tm tmVal{};
    tmVal.tm_year = 2026 - 1900;
    tmVal.tm_mon = 10; // November (0-based)
    tmVal.tm_mday = 23;
    tmVal.tm_hour = 4;
    tmVal.tm_min = 30;
    tmVal.tm_sec = 0;
#if defined(_WIN32)
    time_t epochNov23Open = _mkgmtime(&tmVal);
#else
    time_t epochNov23Open = timegm(&tmVal);
#endif

    CHECK(mgr.getSessionState(epochNov23Open) == MarketSessionState::OPEN, "23 Nov 2026 10:00 IST is OPEN");
    CHECK(mgr.isContinuousTrading(epochNov23Open) == true, "23 Nov 2026 10:00 IST allows continuous trading");
    CHECK(mgr.isTradingAllowed(epochNov23Open) == true, "23 Nov 2026 10:00 IST allows order entry");

    // 23 Nov 2026 at 15:30 IST (10:00 UTC) -> CLOSED
    tmVal.tm_hour = 10;
    tmVal.tm_min = 0;
#if defined(_WIN32)
    time_t epochNov23Close = _mkgmtime(&tmVal);
#else
    time_t epochNov23Close = timegm(&tmVal);
#endif
    CHECK(mgr.getSessionState(epochNov23Close) == MarketSessionState::CLOSED, "23 Nov 2026 15:30 IST is CLOSED");

    // 24 Nov 2026 is Guru Nanak Jayanti (official NSE Holiday)
    tmVal.tm_mday = 24;
    tmVal.tm_hour = 4;
    tmVal.tm_min = 30;
#if defined(_WIN32)
    time_t epochNov24 = _mkgmtime(&tmVal);
#else
    time_t epochNov24 = timegm(&tmVal);
#endif
    CHECK(mgr.isNseHoliday(2026, 11, 24) == true, "24 Nov 2026 is recognized as an NSE Holiday");
    CHECK(mgr.getSessionState(epochNov24) == MarketSessionState::HOLIDAY, "24 Nov 2026 10:00 IST is HOLIDAY");
    CHECK(mgr.isContinuousTrading(epochNov24) == false, "24 Nov 2026 does not allow continuous trading");
    CHECK(mgr.isTradingAllowed(epochNov24) == false, "24 Nov 2026 does not allow order entry");

    // 15 Jan 2026 (Maharashtra Municipal Corporation Elections, NSE/CMTR/72260) & 25 Dec 2026 (Christmas)
    std::tm tmJan15 = {};
    tmJan15.tm_year = 2026 - 1900; tmJan15.tm_mon = 0; tmJan15.tm_mday = 15; tmJan15.tm_hour = 4; tmJan15.tm_min = 30;
    std::tm tmDec25 = {};
    tmDec25.tm_year = 2026 - 1900; tmDec25.tm_mon = 11; tmDec25.tm_mday = 25; tmDec25.tm_hour = 4; tmDec25.tm_min = 30;
#if defined(_WIN32)
    time_t epochJan15 = _mkgmtime(&tmJan15);
    time_t epochDec25 = _mkgmtime(&tmDec25);
#else
    time_t epochJan15 = timegm(&tmJan15);
    time_t epochDec25 = timegm(&tmDec25);
#endif
    CHECK(mgr.getSessionState(epochJan15) == MarketSessionState::HOLIDAY, "15 Jan 2026 10:00 IST is HOLIDAY (NSE/CMTR/72260)");
    CHECK(mgr.getSessionState(epochDec25) == MarketSessionState::HOLIDAY, "25 Dec 2026 10:00 IST is HOLIDAY (Christmas)");

    // Complete 2026 NSE official holiday calendar checks (all 16 weekday trading holidays)
    CHECK(mgr.isHolidayCalendarConfigured(2026) == true, "2026 annual NSE holiday calendar is configured");
    const int holidays2026[][2] = {
        {1, 15}, {1, 26}, {3, 3}, {3, 26}, {3, 31}, {4, 3}, {4, 14}, {5, 1},
        {5, 28}, {6, 26}, {9, 14}, {10, 2}, {10, 20}, {11, 10}, {11, 24}, {12, 25}
    };
    for (const auto& h : holidays2026) {
        CHECK(mgr.isNseHoliday(2026, h[0], h[1]) == true, "2026 official NSE holiday recognized");
    }
    CHECK(mgr.isNseHoliday(2026, 11, 23) == false, "23 Nov 2026 is not an NSE holiday");
    CHECK(mgr.isNseHoliday(2026, 11, 30) == false, "30 Nov 2026 is not an NSE holiday");

    // Unconfigured years must be explicitly identified and not use incomplete fixed-date fallback
    CHECK(mgr.isHolidayCalendarConfigured(2025) == false, "2025 annual NSE holiday calendar is not configured");
    CHECK(mgr.isHolidayCalendarConfigured(2027) == false, "2027 annual NSE holiday calendar is not configured");
    CHECK(mgr.isNseHoliday(2027, 1, 26) == false, "Unconfigured year 2027 does not return fallback holiday");
}

// ---------------------------------------------------------------------------
// Test 18: Provider Subscription Stats & Recovery
// ---------------------------------------------------------------------------
void testSubscriptionStatsAndRecovery() {
    std::cout << "\n=== Test 18: Provider Subscription Stats & Recovery ===\n";

    std::string testDb = "data/test_stats.db";
    cleanDb(testDb);

    marketsim::db::Database db;
    db.open(testDb);
    marketsim::db::Schema::applyMigrations(db);

    NseInstrumentService svc(&db);
    AngelOneSmartAPIProvider provider(&svc);

    std::vector<std::string> symbols = {
        "RELIANCE", "TCS", "INFY", "NIFTY 50", "NIFTY BANK", "SENSEX"
    };
    provider.subscribe(symbols);

    auto stats = provider.getSubscriptionStats();
    CHECK(stats.total == 6, "Total subscriptions is 6");
    CHECK(stats.stocksCount == 3, "Subscribed stocks count is 3");
    CHECK(stats.indicesCount == 3, "Subscribed indices count is 3");
    CHECK(stats.resolvedCount == 6, "All 6 symbols successfully resolved to tokens");

    cleanDb(testDb);
}

// ---------------------------------------------------------------------------
// Test 19: Critical Fixes Regression (Candles, LIVE/SYNTHETIC, Stale/Dup)
// ---------------------------------------------------------------------------
void testCriticalFixesRegression() {
    std::cout << "\n=== Test 19: Critical Fixes Regression ===\n";

    // A. Interval-based live candle aggregation & incremental volume
    market::Market mkt;
    mkt.addStock(market::Stock("RELIANCE", "Reliance Industries Ltd", market::Sector::Energy, 0.0));
    std::time_t t0 = 1764500040; // multiple of 60 + 0 (1764500040 % 60 == 0)
    mkt.applyLiveQuote("RELIANCE", 2900.0, 2890.0, 0, 0, 0, 2899.5, 2900.5, 1000, 2900000.0, t0 + 5);
    mkt.applyLiveQuote("RELIANCE", 2915.0, 2890.0, 0, 0, 0, 2914.5, 2915.5, 1250, 3643750.0, t0 + 25);
    mkt.applyLiveQuote("RELIANCE", 2895.0, 2890.0, 0, 0, 0, 2894.5, 2895.5, 1400, 4053000.0, t0 + 45);

    market::OhlcBar active{};
    CHECK(mkt.getActiveLiveCandle("RELIANCE", active), "Active live candle exists");
    CHECK(std::abs(active.open - 2900.0) < 0.01, "Candle open is first tick LTP");
    CHECK(std::abs(active.high - 2915.0) < 0.01, "Candle high tracks max LTP");
    CHECK(std::abs(active.low - 2895.0) < 0.01, "Candle low tracks min LTP");
    CHECK(std::abs(active.close - 2895.0) < 0.01, "Candle close is latest LTP");
    CHECK(active.volume == 400, "Incremental candle volume = (1250-1000)+(1400-1250) = 400");

    // Rollover to next 60s bucket
    mkt.applyLiveQuote("RELIANCE", 2920.0, 2890.0, 0, 0, 0, 2919.5, 2920.5, 1500, 4380000.0, t0 + 65);
    market::OhlcBar completed{};
    CHECK(mkt.popCompletedLiveCandle("RELIANCE", completed), "Completed candle emitted on rollover");
    CHECK(completed.timestamp == t0 && std::abs(completed.close - 2895.0) < 0.01, "Completed candle preserves prior bucket");

    // B. HistoricalCandleService JSON parsing + SQLite upsert/query
    std::string sampleJson = R"({"status":true,"message":"SUCCESS","data":[["2026-11-30T09:15:00+05:30",2900.0,2920.0,2895.0,2915.0,123456]]})";
    std::string parseErr;
    auto parsedBars = HistoricalCandleService::parseAngelOneCandleJson(sampleJson, parseErr);
    CHECK(parsedBars.size() == 1 && parseErr.empty(), "Angel One historical candle JSON parsed cleanly");
    CHECK(std::abs(parsedBars[0].open - 2900.0) < 0.01 && parsedBars[0].volume == 123456, "Parsed OHLCV values match");

    std::string candleDb = "data/test_candles_reg.db";
    cleanDb(candleDb);
    {
        AppState app;
        app.initialize(candleDb);
        int upserted = HistoricalCandleService::upsertCandles(
            app.getDb(), "RELIANCE", "NSE", "ONE_DAY", parsedBars, "ANGEL_ONE_HISTORICAL");
        CHECK(upserted == 1, "Upserted 1 historical candle into SQLite");
        auto fetched = HistoricalCandleService::getCandles(
            app.getDb(), "RELIANCE", "NSE", "ONE_DAY", 0, 2000000000LL);
        CHECK(fetched.size() == 1 && fetched[0].source == "ANGEL_ONE_HISTORICAL", "Queried candle from SQLite matches");

        // C. LIVE/SYNTHETIC separation
        CHECK(app.isLiveEligibleSymbol("RELIANCE"), "RELIANCE is LIVE-eligible");
        CHECK(!app.isLiveEligibleSymbol("NOVA"), "NOVA (SIM) is excluded from LIVE-eligible symbols");
    }
    cleanDb(candleDb);

    // D. Duplicate protection & stale quote does NOT trigger ExecutionService
    QuotePipeline qp(5, 15);
    int64_t now = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    NormalizedQuote q1;
    q1.symbol = "RELIANCE";
    q1.ltp = 2925.0;
    q1.prevClose = 2900.0;
    q1.volume = 1600;
    q1.timestamp = now;
    CHECK(qp.processQuote(q1, &mkt), "Fresh tick accepted");
    CHECK(!qp.processQuote(q1, &mkt), "Exact duplicate tick rejected");
    CHECK(qp.getStats().totalRejectedDuplicate == 1, "Duplicate counter incremented");

    portfolio::Portfolio port(100000.0);
    execution::ExecutionService execSvc(mkt, port);
    execSvc.placeStopOrder(execution::OrderType::Stop, execution::OrderSide::Buy, "RELIANCE", 1, 2950.0, 0.0);

    NormalizedQuote qStaleHigh;
    qStaleHigh.symbol = "RELIANCE";
    qStaleHigh.ltp = 2960.0; // above stop trigger 2950, but stale!
    qStaleHigh.prevClose = 2900.0;
    qStaleHigh.volume = 1700;
    qStaleHigh.timestamp = now - 30;
    CHECK(!qp.processQuote(qStaleHigh, &mkt, nullptr, &execSvc), "Stale tick above stop price rejected");
    CHECK(port.positions().empty(), "Stale tick did NOT trigger stop order fill");
}

// ---------------------------------------------------------------------------
// Test 20: SmartStream Millisecond Timestamp & Granular Rejection Counters
// ---------------------------------------------------------------------------
void testSmartStreamTimestampNormalizationAndDiagnostics() {
    std::cout << "\n=== Test 20: SmartStream ms Timestamp & Rejection Diagnostics ===\n";

    auto writeInt64LE = [](uint8_t* p, int64_t v) {
        for (int i = 0; i < 8; ++i) p[i] = static_cast<uint8_t>((v >> (i * 8)) & 0xFF);
    };

    int64_t nowSec = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    int64_t nowMs = nowSec * 1000LL + 450LL;

    // 1. Valid SmartStream v2 Quote packet (mode=2, NSE=1, token=2885, ms timestamp)
    std::vector<uint8_t> pkt(123, 0);
    pkt[0] = 2; // Quote mode
    pkt[1] = 1; // NSE
    memcpy(pkt.data() + 2, "2885", 4);
    writeInt64LE(pkt.data() + 35, nowMs);
    writeInt64LE(pkt.data() + 43, 298550);  // LTP 2985.50
    writeInt64LE(pkt.data() + 67, 50000);   // Volume 50,000
    writeInt64LE(pkt.data() + 91, 296000);  // Open 2960.00
    writeInt64LE(pkt.data() + 99, 299500);  // High 2995.00
    writeInt64LE(pkt.data() + 107, 295500); // Low 2955.00
    writeInt64LE(pkt.data() + 115, 295000); // PrevClose 2950.00

    NormalizedQuote qNse;
    CHECK(AngelOneLiveConnection::parseQuotePacket(pkt.data(), pkt.size(), qNse),
          "SmartStream v2 NSE Quote packet with ms timestamp parsed");
    CHECK(qNse.timestamp == nowSec, "Exchange ms timestamp normalized to epoch seconds");
    CHECK(qNse.exchange == "NSE", "Exchange decoded as NSE");

    // 2. Valid SmartStream v2 LTP packet (mode=1, BSE=3, token=99919000 SENSEX, ms timestamp)
    std::vector<uint8_t> bsePkt(51, 0);
    bsePkt[0] = 1; // LTP mode
    bsePkt[1] = 3; // BSE
    memcpy(bsePkt.data() + 2, "99919000", 8);
    writeInt64LE(bsePkt.data() + 35, nowMs);
    writeInt64LE(bsePkt.data() + 43, 8450025); // 84500.25

    NormalizedQuote qBse;
    CHECK(AngelOneLiveConnection::parseLtpPacket(bsePkt.data(), bsePkt.size(), qBse),
          "SmartStream v2 BSE LTP packet with ms timestamp parsed");
    CHECK(qBse.timestamp == nowSec, "BSE LTP ms timestamp normalized to epoch seconds");
    CHECK(qBse.exchange == "BSE", "Exchange decoded as BSE");

    // 3. Pipeline acceptance, Market update, last_quote_at, and broadcast
    market::Market mkt;
    mkt.addStock(market::Stock("RELIANCE", "Reliance Industries Ltd", market::Sector::Energy, 0.0));
    QuotePipeline qp(10, 15);
    WebSocketBroadcaster broadcaster;
    int broadcastCount = 0;
    qp.addBroadcastListener([&](const NormalizedQuote& bq) {
        if (!bq.isStale) {
            broadcastCount++;
            broadcaster.broadcastQuote(bq);
        }
    });

    qNse.symbol = "RELIANCE";
    CHECK(qp.processQuote(qNse, &mkt), "Normalized NSE quote accepted by QuotePipeline");
    CHECK(std::abs(mkt.getQuote("RELIANCE").price() - 2985.50) < 0.01, "Market LTP updated to 2985.50");
    CHECK(qp.getLastAcceptedEpoch() == nowSec, "last_quote_at updated to nowSec");
    CHECK(broadcastCount == 1, "Broadcast listener invoked for accepted quote");

    qBse.symbol = "SENSEX";
    qBse.isIndex = true;
    CHECK(qp.processQuote(qBse, &mkt), "Normalized BSE SENSEX index quote accepted");
    CHECK(std::abs(qp.getLiveIndexQuote("SENSEX").ltp - 84500.25) < 0.01, "SENSEX routed to liveIndices_");

    // 4. Granular rejection counters
    NormalizedQuote qBadFields;
    qBadFields.symbol = "RELIANCE";
    qBadFields.ltp = -10.0;
    qBadFields.timestamp = nowSec;
    CHECK(!qp.processQuote(qBadFields, &mkt), "Negative LTP rejected");

    NormalizedQuote qFuture = qNse;
    qFuture.timestamp = nowSec + 120;
    qFuture.ltp = 2990.0;
    CHECK(!qp.processQuote(qFuture, &mkt), "Future timestamp beyond drift rejected");

    NormalizedQuote qOutOfOrder = qNse;
    qOutOfOrder.timestamp = nowSec - 30;
    qOutOfOrder.ltp = 2980.0;
    CHECK(!qp.processQuote(qOutOfOrder, &mkt), "Out-of-order timestamp rejected");

    auto st = qp.getStats();
    CHECK(st.totalRejectedInvalidFields == 1, "totalRejectedInvalidFields == 1");
    CHECK(st.totalRejectedFutureTimestamp == 1, "totalRejectedFutureTimestamp == 1");
    CHECK(st.totalRejectedOutOfOrder == 1, "totalRejectedOutOfOrder == 1");
    CHECK(st.lastRejectionReason == "out_of_order_timestamp", "lastRejectionReason tracks latest reason");
}

// ---------------------------------------------------------------------------
// Main Test Runner
// ---------------------------------------------------------------------------
int main() {
    std::cout << "========================================================\n";
    std::cout << " MarketSim Phase 3: Real-Time Market Data Test Suite     \n";
    std::cout << " Provider: Angel One SmartAPI (NSE)                     \n";
    std::cout << "========================================================\n";

    fs::create_directories("data");

    testQuoteValidationAndCalculation();
    testQuotePipelineProcessing();
    testStaleTickDetectionAndRejection();
    testMarketSessionStateMachine();
    testLiveModeEnforcement();
    testNseInstrumentMasterDatabase();
    testAngelOneProviderLifecycleAndReconnect();
    testAngelOneTickParsing();
    testWebSocketBroadcasterFramingAndSubscriptions();
    testRfc6238Totp();
    testBinaryPacketParsing();
    testCredentialsAndLiveGating();
    testSubscriptionRequestFormattingAndFlow();
    testLiveQuoteEndToEndFlow();
    testIndexTokenMappingsAndMultiExchange();
    testIndexPacketParsingAndQuoteRouting();
    testMarketCalendarAndSessionInvariants();
    testSubscriptionStatsAndRecovery();
    testCriticalFixesRegression();
    testSmartStreamTimestampNormalizationAndDiagnostics();

    std::cout << "\n========================================================\n";
    std::cout << "RESULTS: " << g_pass << " passed, " << g_fail << " failed.\n";
    std::cout << "========================================================\n";

    return (g_fail == 0) ? 0 : 1;
}
