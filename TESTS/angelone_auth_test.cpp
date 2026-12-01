// TESTS/angelone_auth_test.cpp
//
// Standalone utility to test real runtime connectivity:
//   1. Public IP resolution via https://api.ipify.org
//   2. Active adapter MAC resolution via GetAdaptersInfo
//   3. Live Angel One SmartAPI REST authentication

#include "backend/market_data/angelone_live_connection.h"

#include <iostream>
#include <string>
#include <fstream>
#include <cstdlib>

using namespace marketsim::market_data;

// Helper to parse local .env file if present
static void loadDotEnvIfPresent() {
    std::ifstream file(".env");
    if (!file.is_open()) return;

    std::string line;
    while (std::getline(file, line)) {
        // trim
        while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.erase(line.begin());
        while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) line.pop_back();

        if (line.empty() || line[0] == '#') continue;

        size_t eq = line.find('=');
        if (eq != std::string::npos) {
            std::string key = line.substr(0, eq);
            std::string val = line.substr(eq + 1);
            if (!val.empty() && ((val.front() == '"' && val.back() == '"') || (val.front() == '\'' && val.back() == '\''))) {
                val = val.substr(1, val.size() - 2);
            }
#ifdef _WIN32
            _putenv_s(key.c_str(), val.c_str());
#else
            setenv(key.c_str(), val.c_str(), 1);
#endif
        }
    }
}

int main() {
    std::cout << "========================================================\n";
    std::cout << " Angel One SmartAPI Real Authentication & Network Test  \n";
    std::cout << "========================================================\n\n";

    // 1. Test Public IP Resolution
    std::cout << "[Step 1] Resolving Public IPv4 via https://api.ipify.org ...\n";
    std::string publicIP = AngelOneLiveConnection::getPublicIP();
    if (publicIP.empty()) {
        std::cerr << "  FAILED: Could not retrieve public IP from api.ipify.org.\n";
    } else {
        std::cout << "  SUCCESS: Public IP detected: " << publicIP << "\n";
    }

    // 2. Test Active MAC Address Resolution
    std::cout << "\n[Step 2] Resolving Active Adapter MAC Address ...\n";
    std::string macAddr = AngelOneLiveConnection::getActiveMacAddress();
    if (macAddr.empty() || macAddr == "00:00:00:00:00:00") {
        std::cerr << "  FAILED: Could not retrieve active MAC address.\n";
    } else {
        std::cout << "  SUCCESS: Active MAC Address: " << macAddr << "\n";
    }

    // 3. Load credentials
    loadDotEnvIfPresent();

    AngelOneLiveCredentials creds;
    auto getEnv = [](const char* name) -> std::string {
        const char* v = std::getenv(name);
        return v ? std::string(v) : "";
    };

    creds.apiKey     = getEnv("ANGELONE_API_KEY");
    creds.clientCode = getEnv("ANGELONE_CLIENT_CODE");
    creds.pin        = getEnv("ANGELONE_PIN");
    creds.totpSecret = getEnv("ANGELONE_TOTP_SECRET");

    std::cout << "\n[Step 3] Checking Credentials ...\n";
    bool hasCreds = !creds.apiKey.empty() && !creds.clientCode.empty() &&
                    !creds.pin.empty() && !creds.totpSecret.empty();

    if (!hasCreds) {
        std::cout << "  Notice: Genuine Angel One credentials not found in .env or environment.\n";
        std::cout << "  Testing endpoint with placeholder credentials to verify network reachability and exact error response...\n";
        creds.apiKey     = "TEST_API_KEY";
        creds.clientCode = "TEST_CLIENT";
        creds.pin        = "0000";
        creds.totpSecret = "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ";
    } else {
        std::cout << "  Genuine credentials found in environment. Proceeding with real authentication...\n";
    }

    // 4. Run authenticate
    std::cout << "\n[Step 4] Calling Angel One loginByPassword endpoint ...\n";
    AngelOneLiveConnection conn;

    std::string lastStatusMsg;
    conn.setStatusCallback([&](ProviderStatus status, const std::string& msg) {
        lastStatusMsg = msg;
        std::cout << "  [Provider Status Callback] " << msg << "\n";
    });

    AngelOneTokens tokens;
    bool authSuccess = conn.authenticate(creds, tokens);

    std::cout << "\n========================================================\n";
    if (authSuccess) {
        std::cout << "RESULT: Angel One Authentication SUCCEEDED!\n";
        std::cout << "jwtToken received (length: " << tokens.jwtToken.length() << ")\n";
        std::cout << "feedToken received (length: " << tokens.feedToken.length() << ")\n";
        return 0;
    } else {
        std::cout << "RESULT: Angel One Authentication FAILED.\n";
        std::cout << "Exact Response / Error: " << lastStatusMsg << "\n";
        std::cout << "========================================================\n";
        return 1;
    }
}
