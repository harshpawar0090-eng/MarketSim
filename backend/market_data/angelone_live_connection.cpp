// backend/market_data/angelone_live_connection.cpp
//
// Angel One SmartAPI live connection — TOTP, REST auth, WSS streaming,
// binary packet parsing, heartbeat, reconnect.
//
// Uses Windows WinHTTP for native HTTPS and WSS (WebSocket over TLS).
// Uses Windows BCrypt for HMAC-SHA1 RFC 6238 TOTP generation.
//
// Credentials are loaded from environment variables ONLY.
// Never hardcode, log, or return credentials to callers.

#include "angelone_live_connection.h"
#include "../api/json_utils.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <vector>
#include <string>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <winhttp.h>
#include <iphlpapi.h>

namespace marketsim::market_data {

// Helper: UTF-8 std::string to std::wstring
static std::wstring toWide(const std::string& str) {
    if (str.empty()) return std::wstring();
    int sizeNeeded = MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), NULL, 0);
    std::wstring wstr(sizeNeeded, 0);
    MultiByteToWideChar(CP_UTF8, 0, str.data(), static_cast<int>(str.size()), &wstr[0], sizeNeeded);
    return wstr;
}

// ===========================================================================
// TOTP implementation (RFC 6238 / RFC 4226)
// ===========================================================================
namespace totp {

static const char kBase32Alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";

std::vector<uint8_t> base32Decode(const std::string& encoded) {
    std::vector<uint8_t> result;
    int buffer = 0;
    int bitsLeft = 0;
    for (char ch : encoded) {
        if (ch == ' ' || ch == '\t' || ch == '=' || ch == '\r' || ch == '\n')
            continue;
        char upper = static_cast<char>(toupper(static_cast<unsigned char>(ch)));
        const char* pos = strchr(kBase32Alphabet, upper);
        if (!pos) continue;  // skip invalid chars
        buffer <<= 5;
        buffer |= static_cast<int>(pos - kBase32Alphabet);
        bitsLeft += 5;
        if (bitsLeft >= 8) {
            bitsLeft -= 8;
            result.push_back(static_cast<uint8_t>((buffer >> bitsLeft) & 0xFF));
        }
    }
    return result;
}

std::vector<uint8_t> hmacSha1(const std::vector<uint8_t>& key,
                               const std::vector<uint8_t>& msg) {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;

    if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(
            &hAlg, BCRYPT_SHA1_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG)))
        throw std::runtime_error("TOTP: BCryptOpenAlgorithmProvider failed");

    DWORD hashLen = 0, cbData = 0;
    BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, reinterpret_cast<PUCHAR>(&hashLen),
                      sizeof(DWORD), &cbData, 0);

    if (!BCRYPT_SUCCESS(BCryptCreateHash(
            hAlg, &hHash, nullptr, 0,
            const_cast<PUCHAR>(key.data()), static_cast<ULONG>(key.size()), 0))) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        throw std::runtime_error("TOTP: BCryptCreateHash failed");
    }

    BCryptHashData(hHash, const_cast<PUCHAR>(msg.data()),
                   static_cast<ULONG>(msg.size()), 0);

    std::vector<uint8_t> digest(hashLen);
    BCryptFinishHash(hHash, digest.data(), hashLen, 0);

    BCryptDestroyHash(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);

    return digest;
}

std::string generateTotp(const std::string& base32Secret, int64_t unixTime) {
    if (unixTime == 0) {
        unixTime = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
    }

    int64_t counter = unixTime / 30;

    // counter as big-endian 8-byte message
    uint8_t msg[8];
    for (int i = 7; i >= 0; --i) {
        msg[i] = static_cast<uint8_t>(counter & 0xFF);
        counter >>= 8;
    }

    auto keyBytes = base32Decode(base32Secret);
    if (keyBytes.empty())
        throw std::runtime_error("TOTP: empty key after base32 decode");

    auto hmac = hmacSha1(keyBytes, {msg, msg + 8});

    // Dynamic truncation
    int offset = hmac.back() & 0x0F;
    uint32_t code = ((uint32_t)(hmac[offset]     & 0x7F) << 24)
                  | ((uint32_t)(hmac[offset + 1] & 0xFF) << 16)
                  | ((uint32_t)(hmac[offset + 2] & 0xFF) <<  8)
                  | ((uint32_t)(hmac[offset + 3] & 0xFF));
    code %= 1000000;

    // Zero-pad to 6 digits
    std::ostringstream oss;
    oss << std::setw(6) << std::setfill('0') << code;
    return oss.str();
}

} // namespace totp

// ===========================================================================
// Credential loader
// ===========================================================================
namespace env {

bool loadCredentials(AngelOneLiveCredentials& creds) {
    auto get = [](const char* name) -> std::string {
        const char* val = std::getenv(name);
        return val ? std::string(val) : std::string{};
    };
    creds.apiKey      = get("ANGELONE_API_KEY");
    creds.clientCode  = get("ANGELONE_CLIENT_CODE");
    creds.pin         = get("ANGELONE_PIN");
    creds.totpSecret  = get("ANGELONE_TOTP_SECRET");

    return !creds.apiKey.empty()
        && !creds.clientCode.empty()
        && !creds.pin.empty()
        && !creds.totpSecret.empty();
}

} // namespace env

// ===========================================================================
// AngelOneLiveConnection implementation
// ===========================================================================

AngelOneLiveConnection::AngelOneLiveConnection() = default;

AngelOneLiveConnection::~AngelOneLiveConnection() {
    stop();
}

void AngelOneLiveConnection::setQuoteCallback(QuoteCallback cb) {
    std::lock_guard<std::mutex> lock(mtx_);
    quoteCallback_ = std::move(cb);
}

void AngelOneLiveConnection::setStatusCallback(StatusCallback cb) {
    std::lock_guard<std::mutex> lock(mtx_);
    statusCallback_ = std::move(cb);
}

bool AngelOneLiveConnection::isRunning() const {
    return running_.load();
}

std::string AngelOneLiveConnection::buildSubscriptionJson(const std::vector<AngelOneSubscriptionEntry>& entries, int mode) {
    if (entries.empty()) return "";

    std::map<int, std::vector<std::string>> byExchange;
    for (const auto& e : entries) {
        if (!e.exchangeToken.empty()) {
            byExchange[e.exchangeType].push_back(e.exchangeToken);
        }
    }
    if (byExchange.empty()) return "";

    std::string tokenList;
    bool firstExch = true;
    for (const auto& [exchType, tokens] : byExchange) {
        if (!firstExch) tokenList += ",";
        firstExch = false;

        tokenList += "{\"exchangeType\":" + std::to_string(exchType) + ",\"tokens\":[";
        for (size_t i = 0; i < tokens.size(); ++i) {
            if (i > 0) tokenList += ",";
            tokenList += "\"" + tokens[i] + "\"";
        }
        tokenList += "]}";
    }

    return "{\"action\":1,\"params\":{"
           "\"mode\":" + std::to_string(mode) + ","
           "\"tokenList\":[" + tokenList + "]"
           "}}";
}

std::string AngelOneLiveConnection::buildSubscriptionJson(const std::vector<std::string>& tokens, int mode) {
    std::vector<AngelOneSubscriptionEntry> entries;
    for (const auto& t : tokens) {
        AngelOneSubscriptionEntry e;
        e.exchangeToken = t;
        e.exchangeType = 1;
        entries.push_back(e);
    }
    return buildSubscriptionJson(entries, mode);
}

std::vector<std::string> AngelOneLiveConnection::getSubscribedTokens() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return std::vector<std::string>(subscribedTokens_.begin(), subscribedTokens_.end());
}

void AngelOneLiveConnection::subscribe(const std::vector<AngelOneSubscriptionEntry>& entries) {
    std::vector<AngelOneSubscriptionEntry> newEntries;
    void* ws = nullptr;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        for (const auto& e : entries) {
            if (subscribedTokens_.insert(e.exchangeToken).second) {
                newEntries.push_back(e);
            }
            tokenToEntry_[e.exchangeToken] = e;
        }
        ws = activeWebSocket_;
    }

    if (ws && !newEntries.empty()) {
        std::string frame = buildSubscriptionJson(newEntries, 2);
        DWORD err = WinHttpWebSocketSend(static_cast<HINTERNET>(ws),
                                         WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
                                         (PVOID)frame.data(), static_cast<DWORD>(frame.size()));
        if (err == ERROR_SUCCESS) {
            std::cerr << "[AngelOneLive] Sent dynamic subscription for "
                      << newEntries.size() << " tokens.\n";
        }
    }
}

void AngelOneLiveConnection::unsubscribe(const std::vector<std::string>& tokens) {
    std::lock_guard<std::mutex> lock(mtx_);
    for (const auto& t : tokens) {
        subscribedTokens_.erase(t);
        tokenToEntry_.erase(t);
    }
}

std::string AngelOneLiveConnection::resolveSymbol(const std::string& exchangeToken) const {
    std::lock_guard<std::mutex> lock(mtx_);
    auto it = tokenToEntry_.find(exchangeToken);
    if (it != tokenToEntry_.end()) return it->second.symbol;
    return {};
}

// ===========================================================================
// Public IP and Network Adapter MAC Resolution
// ===========================================================================

std::string AngelOneLiveConnection::getPublicIP() {
    static std::string cachedIP;
    if (!cachedIP.empty()) return cachedIP;

    HINTERNET hSession = WinHttpOpen(L"MarketSim/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return "";

    WinHttpSetTimeouts(hSession, 5000, 5000, 5000, 5000);

    HINTERNET hConnect = WinHttpConnect(hSession, L"api.ipify.org", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        return "";
    }

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", L"/",
                                           NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                           WINHTTP_FLAG_SECURE);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return "";
    }

    std::string ip;
    if (WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                           WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(hRequest, NULL)) {
        DWORD bytesAvailable = 0;
        while (WinHttpQueryDataAvailable(hRequest, &bytesAvailable) && bytesAvailable > 0) {
            std::vector<char> buf(bytesAvailable + 1, 0);
            DWORD bytesRead = 0;
            if (WinHttpReadData(hRequest, buf.data(), bytesAvailable, &bytesRead) && bytesRead > 0) {
                ip.append(buf.data(), bytesRead);
            }
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    while (!ip.empty() && (ip.back() == '\r' || ip.back() == '\n' || ip.back() == ' ' || ip.back() == '\t')) {
        ip.pop_back();
    }

    if (!ip.empty()) {
        cachedIP = ip;
    }
    return ip;
}

std::string AngelOneLiveConnection::getActiveMacAddress() {
    ULONG bufLen = sizeof(IP_ADAPTER_INFO) * 16;
    std::vector<uint8_t> buffer(bufLen);
    PIP_ADAPTER_INFO pAdapterInfo = reinterpret_cast<PIP_ADAPTER_INFO>(buffer.data());

    DWORD dwStatus = GetAdaptersInfo(pAdapterInfo, &bufLen);
    if (dwStatus == ERROR_BUFFER_OVERFLOW) {
        buffer.resize(bufLen);
        pAdapterInfo = reinterpret_cast<PIP_ADAPTER_INFO>(buffer.data());
        dwStatus = GetAdaptersInfo(pAdapterInfo, &bufLen);
    }

    if (dwStatus == ERROR_SUCCESS) {
        std::string fallbackMac;
        for (PIP_ADAPTER_INFO curr = pAdapterInfo; curr != nullptr; curr = curr->Next) {
            if (curr->AddressLength != 6 || curr->Type == MIB_IF_TYPE_LOOPBACK) {
                continue;
            }

            bool nonZero = false;
            for (UINT i = 0; i < curr->AddressLength; ++i) {
                if (curr->Address[i] != 0) {
                    nonZero = true;
                    break;
                }
            }
            if (!nonZero) continue;

            char macBuf[32];
            snprintf(macBuf, sizeof(macBuf), "%02x:%02x:%02x:%02x:%02x:%02x",
                     curr->Address[0], curr->Address[1], curr->Address[2],
                     curr->Address[3], curr->Address[4], curr->Address[5]);

            // Prefer adapter with an active IPv4 address
            std::string ipStr = curr->IpAddressList.IpAddress.String;
            if (!ipStr.empty() && ipStr != "0.0.0.0") {
                return std::string(macBuf);
            }

            if (fallbackMac.empty()) {
                fallbackMac = macBuf;
            }
        }
        if (!fallbackMac.empty()) {
            return fallbackMac;
        }
    }
    return "";
}

// ---------------------------------------------------------------------------
// REST Authentication via WinHTTP
// ---------------------------------------------------------------------------
bool AngelOneLiveConnection::authenticate(const AngelOneLiveCredentials& creds,
                                           AngelOneTokens& tokens) {
    // 1. Retrieve actual public IPv4 address using https://api.ipify.org
    std::string publicIP = getPublicIP();
    if (publicIP.empty()) {
        emitStatus(ProviderStatus::Failed,
                   "Failed to retrieve public IP address from https://api.ipify.org");
        return false;
    }

    // 2. Retrieve actual MAC address of the active network adapter
    std::string macAddress = getActiveMacAddress();
    if (macAddress.empty()) {
        emitStatus(ProviderStatus::Failed,
                   "Failed to retrieve MAC address of active network adapter");
        return false;
    }

    // Generate TOTP
    std::string totpCode;
    try {
        totpCode = totp::generateTotp(creds.totpSecret);
    } catch (const std::exception& ex) {
        emitStatus(ProviderStatus::Failed,
                   std::string("TOTP generation failed: ") + ex.what());
        return false;
    }

    // Build request JSON — do NOT log credentials
    std::string body = "{\"clientcode\":\"" + creds.clientCode
                     + "\",\"password\":\"" + creds.pin
                     + "\",\"totp\":\"" + totpCode + "\"}";

    HINTERNET hSession = WinHttpOpen(L"MarketSim/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        emitStatus(ProviderStatus::Failed, "WinHttpOpen failed for REST auth");
        return false;
    }

    HINTERNET hConnect = WinHttpConnect(hSession, L"apiconnect.angelone.in", INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!hConnect) {
        WinHttpCloseHandle(hSession);
        emitStatus(ProviderStatus::Failed, "WinHttpConnect failed for apiconnect.angelone.in");
        return false;
    }

    HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"POST",
                                           L"/rest/auth/angelbroking/user/v1/loginByPassword",
                                           NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                           WINHTTP_FLAG_SECURE);
    if (!hRequest) {
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        emitStatus(ProviderStatus::Failed, "WinHttpOpenRequest failed for loginByPassword");
        return false;
    }

    // Required headers (all fields per SmartAPI REST auth specification)
    std::wstring headers = L"X-PrivateKey: " + toWide(creds.apiKey) + L"\r\n"
                         + L"X-UserType: USER\r\n"
                         + L"X-SourceID: WEB\r\n"
                         + L"X-ClientLocalIP: 127.0.0.1\r\n"
                         + L"X-ClientPublicIP: " + toWide(publicIP) + L"\r\n"
                         + L"X-MACAddress: " + toWide(macAddress) + L"\r\n"
                         + L"Accept: application/json\r\n"
                         + L"Content-Type: application/json\r\n";

    BOOL bRes = WinHttpAddRequestHeaders(hRequest, headers.c_str(), static_cast<DWORD>(-1L),
                                         WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
    if (!bRes) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        emitStatus(ProviderStatus::Failed, "WinHttpAddRequestHeaders failed");
        return false;
    }

    bRes = WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                              (LPVOID)body.data(), static_cast<DWORD>(body.size()),
                              static_cast<DWORD>(body.size()), 0);
    if (!bRes) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        emitStatus(ProviderStatus::Failed, "WinHttpSendRequest failed for loginByPassword");
        return false;
    }

    bRes = WinHttpReceiveResponse(hRequest, NULL);
    if (!bRes) {
        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        emitStatus(ProviderStatus::Failed, "WinHttpReceiveResponse failed for loginByPassword");
        return false;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);

    std::string responseBody;
    DWORD bytesAvailable = 0;
    while (WinHttpQueryDataAvailable(hRequest, &bytesAvailable) && bytesAvailable > 0) {
        std::vector<char> buf(bytesAvailable + 1, 0);
        DWORD bytesRead = 0;
        if (WinHttpReadData(hRequest, buf.data(), bytesAvailable, &bytesRead) && bytesRead > 0) {
            responseBody.append(buf.data(), bytesRead);
        }
    }

    WinHttpCloseHandle(hRequest);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    if (statusCode != 200) {
        emitStatus(ProviderStatus::Failed,
                   "AngelOne REST auth HTTP " + std::to_string(statusCode) + ": " + responseBody);
        return false;
    }

    auto extractField = [&](const std::string& json, const std::string& key) -> std::string {
        std::string search = "\"" + key + "\":\"";
        size_t pos = json.find(search);
        if (pos == std::string::npos) return {};
        pos += search.size();
        size_t end = json.find('"', pos);
        if (end == std::string::npos) return {};
        return json.substr(pos, end - pos);
    };

    tokens.jwtToken     = extractField(responseBody, "jwtToken");
    tokens.refreshToken = extractField(responseBody, "refreshToken");
    tokens.feedToken    = extractField(responseBody, "feedToken");

    if (tokens.jwtToken.empty()) {
        emitStatus(ProviderStatus::Failed,
                   "AngelOne REST auth: jwtToken missing. Server response: " + responseBody);
        return false;
    }

    return true;
}

// ---------------------------------------------------------------------------
// Binary packet parsing (little-endian per SmartAPI specification)
// ---------------------------------------------------------------------------

static inline int32_t readInt32LE(const uint8_t* p) {
    return static_cast<int32_t>(
        (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
        ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24));
}
static inline int64_t readInt64LE(const uint8_t* p) {
    return static_cast<int64_t>(
        (uint64_t)p[0] | ((uint64_t)p[1] << 8) | ((uint64_t)p[2] << 16) |
        ((uint64_t)p[3] << 24) | ((uint64_t)p[4] << 32) | ((uint64_t)p[5] << 40) |
        ((uint64_t)p[6] << 48) | ((uint64_t)p[7] << 56));
}

// ---------------------------------------------------------------------------
// Correct Angel One SmartStream V2 binary packet layout (official spec):
//
//   Common header (all modes):
//     Offset 0:     subscription mode (uint8)       1=LTP, 2=Quote
//     Offset 1:     exchange type (uint8)            1=NSE CM, 3=BSE CM
//     Offset 2–26:  token (25 bytes ASCII, null-padded)
//     Offset 27–34: sequence number (int64 LE, 8 bytes) — skipped
//     Offset 35–42: exchange timestamp (int64 LE, 8 bytes, epoch milliseconds)
//     Offset 43–50: LTP in paise (int64 LE, 8 bytes)
//
//   LTP mode (mode=1): 51 bytes total.
//
//   Quote mode (mode=2): 123 bytes total.  Additional fields after offset 50:
//     Offset 51–58:  last traded qty   (int64 LE)
//     Offset 59–66:  avg traded price  (int64 LE, paise)
//     Offset 67–74:  volume today      (int64 LE)
//     Offset 75–82:  total buy qty     (double LE)
//     Offset 83–90:  total sell qty    (double LE)
//     Offset 91–98:  open  (int64 LE, paise)
//     Offset 99–106: high  (int64 LE, paise)
//     Offset 107–114:low   (int64 LE, paise)
//     Offset 115–122:close (int64 LE, paise)
// ---------------------------------------------------------------------------

static constexpr size_t kLtpPacketMinSize   = 51;
static constexpr size_t kQuotePacketMinSize  = 123;

static inline int64_t normalizeExchangeTimestampSec(int64_t rawTs, int64_t fallbackSec) {
    if (rawTs <= 0) return fallbackSec;
    // SmartStream v2 binary packets encode exchange_timestamp in epoch milliseconds (>= 1e12).
    if (rawTs >= 1000000000000LL) {
        return rawTs / 1000LL;
    }
    return rawTs;
}

static inline std::string exchangeTypeToString(uint8_t exchangeType) {
    return (exchangeType == 3) ? "BSE" : "NSE";
}

bool AngelOneLiveConnection::parseLtpPacket(const uint8_t* data, size_t len,
                                              NormalizedQuote& quote) {
    if (!data || len < kLtpPacketMinSize) return false;

    uint8_t subType = data[0];
    if (subType != 1) return false;  // not LTP mode
    uint8_t exchangeType = data[1];

    // Token: offset 2, 25 bytes, null-padded ASCII
    char tokenBuf[26] = {};
    memcpy(tokenBuf, data + 2, 25);
    std::string exchangeToken = tokenBuf;
    while (!exchangeToken.empty() &&
           (exchangeToken.back() == '\0' || exchangeToken.back() == ' '))
        exchangeToken.pop_back();

    if (exchangeToken.empty()) return false;

    // Offset 35: exchange timestamp (int64 LE, ms in SmartStream v2)
    int64_t exchTimestamp = readInt64LE(data + 35);
    // Offset 43: LTP in paise (int64 LE)
    int64_t ltpPaise      = readInt64LE(data + 43);

    if (ltpPaise <= 0) return false;

    auto nowEpoch = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    quote = {};
    quote.exchangeToken = exchangeToken;
    quote.exchange      = exchangeTypeToString(exchangeType);
    quote.ltp           = static_cast<double>(ltpPaise) / 100.0;  // paise → INR
    quote.timestamp     = normalizeExchangeTimestampSec(exchTimestamp, nowEpoch);
    quote.receivedAt    = nowEpoch;
    return true;
}

bool AngelOneLiveConnection::parseQuotePacket(const uint8_t* data, size_t len,
                                               NormalizedQuote& quote) {
    if (!data || len < kQuotePacketMinSize) return false;

    uint8_t subType = data[0];
    if (subType != 2) return false;
    uint8_t exchangeType = data[1];

    // Token: offset 2, 25 bytes, null-padded ASCII
    char tokenBuf[26] = {};
    memcpy(tokenBuf, data + 2, 25);
    std::string exchangeToken = tokenBuf;
    while (!exchangeToken.empty() &&
           (exchangeToken.back() == '\0' || exchangeToken.back() == ' '))
        exchangeToken.pop_back();
    if (exchangeToken.empty()) return false;

    // Offset 35: exchange timestamp (int64 LE, ms in SmartStream v2)
    int64_t exchTimestamp  = readInt64LE(data + 35);
    // Offset 43: LTP in paise (int64 LE)
    int64_t ltpPaise       = readInt64LE(data + 43);
    if (ltpPaise <= 0) return false;

    // Offset 51: last traded quantity (int64 LE)
    int64_t lastTradedQty  = readInt64LE(data + 51);
    // Offset 59: avg traded price in paise (int64 LE)
    // int64_t avgTradedPaise = readInt64LE(data + 59);  // unused for now
    // Offset 67: volume traded today (int64 LE)
    int64_t volTraded      = readInt64LE(data + 67);

    // Offset 75: total buy qty (double LE)
    // double totalBuyQty; memcpy(&totalBuyQty, data + 75, 8);
    // Offset 83: total sell qty (double LE)
    // double totalSellQty; memcpy(&totalSellQty, data + 83, 8);

    // Offset 91:  open  (int64 LE, paise)
    int64_t openPaise  = std::max<int64_t>(0, readInt64LE(data + 91));
    // Offset 99:  high  (int64 LE, paise)
    int64_t highPaise  = std::max<int64_t>(0, readInt64LE(data + 99));
    // Offset 107: low   (int64 LE, paise)
    int64_t lowPaise   = std::max<int64_t>(0, readInt64LE(data + 107));
    // Offset 115: close/prev close (int64 LE, paise)
    int64_t closePaise = std::max<int64_t>(0, readInt64LE(data + 115));

    auto nowEpoch = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();

    quote = {};
    quote.exchangeToken = exchangeToken;
    quote.exchange      = exchangeTypeToString(exchangeType);
    quote.ltp           = static_cast<double>(ltpPaise)  / 100.0;
    quote.open          = static_cast<double>(openPaise)  / 100.0;
    quote.high          = static_cast<double>(highPaise)  / 100.0;
    quote.low           = static_cast<double>(lowPaise)   / 100.0;
    quote.prevClose     = static_cast<double>(closePaise) / 100.0;
    quote.close         = quote.prevClose;
    // Use volume if non-zero, otherwise fall back to lastTradedQty
    long long rawVol    = (volTraded > 0) ? volTraded : ((lastTradedQty > 0) ? lastTradedQty : 0);
    quote.volume        = rawVol;
    quote.turnover      = quote.ltp * static_cast<double>(quote.volume);
    quote.timestamp     = normalizeExchangeTimestampSec(exchTimestamp, nowEpoch);
    quote.receivedAt    = nowEpoch;
    return true;
}

// ---------------------------------------------------------------------------
// Subscription JSON — SmartAPI SmartStream format
// ---------------------------------------------------------------------------
bool AngelOneLiveConnection::sendSubscription(void* hWebSocketPtr) {
    HINTERNET hWebSocket = static_cast<HINTERNET>(hWebSocketPtr);
    if (!hWebSocket) return false;

    std::vector<AngelOneSubscriptionEntry> entries;
    {
        std::lock_guard<std::mutex> lock(mtx_);
        for (const auto& [token, entry] : tokenToEntry_) {
            entries.push_back(entry);
        }
    }
    if (entries.empty()) return true;

    std::string frame = buildSubscriptionJson(entries, 2);

    DWORD err = WinHttpWebSocketSend(hWebSocket, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
                                     (PVOID)frame.data(), static_cast<DWORD>(frame.size()));
    if (err == ERROR_SUCCESS) {
        subscriptionsEstablished_.store(true);
        std::cerr << "[AngelOneLive] Sent SmartStream subscription frame for "
                  << entries.size() << " instrument tokens.\n";
    } else {
        subscriptionsEstablished_.store(false);
        std::cerr << "[AngelOneLive] WinHttpWebSocketSend subscription error: " << err << "\n";
    }
    return (err == ERROR_SUCCESS);
}

AngelOneLiveConnection::ConnectionTelemetry AngelOneLiveConnection::getTelemetry() const {
    ConnectionTelemetry t;
    t.workerRunning = running_.load();
    t.authSucceeded = authSucceeded_.load();
    t.wsConnected = wsConnected_.load();
    t.subscriptionsEstablished = subscriptionsEstablished_.load();
    t.lastHeartbeatEpoch = lastHeartbeatEpoch_.load();
    return t;
}

std::string AngelOneLiveConnection::getJwtToken() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return tokens_.jwtToken;
}

// ---------------------------------------------------------------------------
// Internal helpers
// ---------------------------------------------------------------------------
void AngelOneLiveConnection::emitQuote(const NormalizedQuote& q) {
    QuoteCallback cb;
    { std::lock_guard<std::mutex> lock(mtx_); cb = quoteCallback_; }
    if (cb) cb(q);
}

void AngelOneLiveConnection::emitStatus(ProviderStatus st, const std::string& msg) {
    std::cerr << "[AngelOneLive] " << msg << "\n";
    StatusCallback cb;
    { std::lock_guard<std::mutex> lock(mtx_); cb = statusCallback_; }
    if (cb) cb(st, msg);
}

// ---------------------------------------------------------------------------
// start() / stop()
// ---------------------------------------------------------------------------
bool AngelOneLiveConnection::start(const AngelOneLiveCredentials& creds) {
    if (running_.load()) return true;

    stopRequested_.store(false);
    running_.store(true);

    workerThread_ = std::thread([this, creds]() {
        this->runLoop(creds);
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    return running_.load();
}

void AngelOneLiveConnection::stop() {
    stopRequested_.store(true);
    if (workerThread_.joinable()) {
        workerThread_.join();
    }
    running_.store(false);
}

// ---------------------------------------------------------------------------
// runLoop — main background worker with WinHTTP WebSocket
// ---------------------------------------------------------------------------
void AngelOneLiveConnection::runLoop(AngelOneLiveCredentials creds) {
    int backoffMs = kInitialBackoffMs;
    int attempt   = 0;

    while (!stopRequested_.load()) {
        attempt++;
        emitStatus(ProviderStatus::Connecting,
                   "Connecting to Angel One SmartAPI (attempt " +
                   std::to_string(attempt) + ")...");

        // 1. Authenticate via REST
        AngelOneTokens tokens;
        {
            std::lock_guard<std::mutex> lock(mtx_);
            tokens_ = {};
        }

        if (!authenticate(creds, tokens)) {
            authSucceeded_.store(false);
            wsConnected_.store(false);
            subscriptionsEstablished_.store(false);
            emitStatus(ProviderStatus::Reconnecting,
                       "Authentication failed; retrying in " +
                       std::to_string(backoffMs / 1000) + "s...");
            if (attempt >= kMaxReconnectAttempts) {
                emitStatus(ProviderStatus::Failed,
                           "Max reconnect attempts reached. Stopping.");
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(backoffMs));
            backoffMs = std::min(backoffMs * 2, kMaxBackoffMs);
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(mtx_);
            tokens_ = tokens;
        }
        authSucceeded_.store(true);

        // 2. Open WebSocket via WinHTTP
        HINTERNET hSession = WinHttpOpen(L"MarketSim/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                         WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!hSession) {
            emitStatus(ProviderStatus::Reconnecting, "WinHttpOpen failed for WebSocket session");
            std::this_thread::sleep_for(std::chrono::milliseconds(backoffMs));
            backoffMs = std::min(backoffMs * 2, kMaxBackoffMs);
            continue;
        }

        HINTERNET hConnect = WinHttpConnect(hSession, L"smartapisocket.angelone.in", INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!hConnect) {
            WinHttpCloseHandle(hSession);
            emitStatus(ProviderStatus::Reconnecting, "WinHttpConnect failed for smartapisocket.angelone.in");
            std::this_thread::sleep_for(std::chrono::milliseconds(backoffMs));
            backoffMs = std::min(backoffMs * 2, kMaxBackoffMs);
            continue;
        }

        HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", L"/smart-stream",
                                               NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                               WINHTTP_FLAG_SECURE);
        if (!hRequest) {
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            emitStatus(ProviderStatus::Reconnecting, "WinHttpOpenRequest failed for WebSocket stream");
            std::this_thread::sleep_for(std::chrono::milliseconds(backoffMs));
            backoffMs = std::min(backoffMs * 2, kMaxBackoffMs);
            continue;
        }

        // Request upgrade to WebSocket
        WinHttpSetOption(hRequest, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, NULL, 0);

        std::wstring wsHeaders = L"Authorization: " + toWide(tokens.jwtToken) + L"\r\n"
                               + L"x-api-key: " + toWide(creds.apiKey) + L"\r\n"
                               + L"x-client-code: " + toWide(creds.clientCode) + L"\r\n"
                               + L"x-feed-token: " + toWide(tokens.feedToken) + L"\r\n";

        WinHttpAddRequestHeaders(hRequest, wsHeaders.c_str(), static_cast<DWORD>(-1L),
                                 WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);

        BOOL bSent = WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0, NULL, 0, 0, 0);
        BOOL bResp = bSent && WinHttpReceiveResponse(hRequest, NULL);

        if (!bResp) {
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            emitStatus(ProviderStatus::Reconnecting, "WebSocket handshake failed; retrying in " +
                       std::to_string(backoffMs / 1000) + "s...");
            std::this_thread::sleep_for(std::chrono::milliseconds(backoffMs));
            backoffMs = std::min(backoffMs * 2, kMaxBackoffMs);
            continue;
        }

        HINTERNET hWebSocket = WinHttpWebSocketCompleteUpgrade(hRequest, 0);
        WinHttpCloseHandle(hRequest);

        if (!hWebSocket) {
            WinHttpCloseHandle(hConnect);
            WinHttpCloseHandle(hSession);
            emitStatus(ProviderStatus::Reconnecting, "WinHttpWebSocketCompleteUpgrade failed; retrying...");
            std::this_thread::sleep_for(std::chrono::milliseconds(backoffMs));
            backoffMs = std::min(backoffMs * 2, kMaxBackoffMs);
            continue;
        }

        {
            std::lock_guard<std::mutex> lock(mtx_);
            activeWebSocket_ = hWebSocket;
        }
        wsConnected_.store(true);
        lastHeartbeatEpoch_.store(std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());

        backoffMs = kInitialBackoffMs;  // reset on success
        attempt   = 0;

        // 3. Subscribe
        sendSubscription(hWebSocket);

        emitStatus(ProviderStatus::Connected,
                   "Connected to Angel One SmartStream. Streaming NSE data.");

        // 4. Reader loop — receive binary frames
        auto lastHeartbeat = std::chrono::steady_clock::now();
        std::vector<uint8_t> rxBuffer(65536);

        while (!stopRequested_.load()) {
            // Heartbeat every 30s
            auto now = std::chrono::steady_clock::now();
            auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - lastHeartbeat).count();
            if (elapsed >= kHeartbeatIntervalSec) {
                const char pingMsg[] = "ping";
                WinHttpWebSocketSend(hWebSocket, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE,
                                     (PVOID)pingMsg, sizeof(pingMsg) - 1);
                lastHeartbeat = now;
            }

            DWORD bytesRead = 0;
            WINHTTP_WEB_SOCKET_BUFFER_TYPE bufType;
            DWORD err = WinHttpWebSocketReceive(hWebSocket, rxBuffer.data(),
                                                static_cast<DWORD>(rxBuffer.size()),
                                                &bytesRead, &bufType);

            if (err != ERROR_SUCCESS) {
                emitStatus(ProviderStatus::Reconnecting, "WebSocket receive error; reconnecting...");
                break;
            }

            if (bufType == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) {
                emitStatus(ProviderStatus::Reconnecting, "WebSocket closed by remote peer; reconnecting...");
                break;
            }

            if (bytesRead == 0) continue;

            // Handle text (e.g. pong or subscription ack)
            if (bufType == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE) {
                lastHeartbeatEpoch_.store(std::chrono::duration_cast<std::chrono::seconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count());
                std::string textMsg(reinterpret_cast<const char*>(rxBuffer.data()), bytesRead);
                if (textMsg == "pong") {
                    continue;
                }
            }

            // Handle binary packet
            if (bufType == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE) {
                lastHeartbeatEpoch_.store(std::chrono::duration_cast<std::chrono::seconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count());
                NormalizedQuote quote;
                bool parsed = false;

                if (bytesRead >= kQuotePacketMinSize && rxBuffer[0] == 2) {
                    parsed = parseQuotePacket(rxBuffer.data(), bytesRead, quote);
                } else if (bytesRead >= kLtpPacketMinSize && rxBuffer[0] == 1) {
                    parsed = parseLtpPacket(rxBuffer.data(), bytesRead, quote);
                }

                if (parsed && !quote.exchangeToken.empty()) {
                    std::string sym;
                    bool isIdx = false;
                    std::string exch = "NSE";
                    {
                        std::lock_guard<std::mutex> lock(mtx_);
                        auto it = tokenToEntry_.find(quote.exchangeToken);
                        if (it != tokenToEntry_.end()) {
                            sym = it->second.symbol;
                            isIdx = it->second.isIndex;
                            exch = (it->second.exchangeType == 3) ? "BSE" : "NSE";
                        }
                    }
                    if (!sym.empty()) {
                        quote.symbol = sym;
                        quote.isIndex = isIdx;
                        quote.exchange = exch;
                        if (quote.isValid()) {
                            emitQuote(quote);
                        }
                    }
                }
            }
        }

        // Clean up socket
        wsConnected_.store(false);
        subscriptionsEstablished_.store(false);
        {
            std::lock_guard<std::mutex> lock(mtx_);
            activeWebSocket_ = nullptr;
        }
        WinHttpWebSocketClose(hWebSocket, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, NULL, 0);
        WinHttpCloseHandle(hWebSocket);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);

        if (stopRequested_.load()) break;

        emitStatus(ProviderStatus::Reconnecting,
                   "Reconnecting in " + std::to_string(backoffMs / 1000) + "s...");
        std::this_thread::sleep_for(std::chrono::milliseconds(backoffMs));
        backoffMs = std::min(backoffMs * 2, kMaxBackoffMs);
    }

    running_.store(false);
    authSucceeded_.store(false);
    wsConnected_.store(false);
    subscriptionsEstablished_.store(false);
    emitStatus(ProviderStatus::Disconnected,
               "Angel One live connection stopped.");
}

} // namespace marketsim::market_data
