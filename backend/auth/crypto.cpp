// backend/auth/crypto.cpp
//
// Password hashing: PBKDF2-SHA256 via Windows BCrypt API (bcrypt.dll).
// SHA-256 for session token hashing: also via BCrypt.
// Requires _WIN32_WINNT >= 0x0600 (BCryptDeriveKeyPBKDF2 needs Vista SP2).
// We build with _WIN32_WINNT=0x0A00 (Windows 10), so this is always available.

#include "crypto.h"

#include <windows.h>
#include <bcrypt.h>

#include <algorithm>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <vector>

// Link bcrypt.lib / -lbcrypt handled in CMakeLists.txt.

namespace marketsim::auth {

// ============================================================================
// Base64 (standard RFC 4648, no line wrapping)
// ============================================================================
static const char kB64Chars[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64Encode(const uint8_t* data, size_t len) {
    std::string result;
    result.reserve(((len + 2) / 3) * 4);
    for (size_t i = 0; i < len; i += 3) {
        uint32_t b = (uint32_t)data[i] << 16;
        if (i + 1 < len) b |= (uint32_t)data[i+1] << 8;
        if (i + 2 < len) b |= (uint32_t)data[i+2];
        result += kB64Chars[(b >> 18) & 0x3F];
        result += kB64Chars[(b >> 12) & 0x3F];
        result += (i + 1 < len) ? kB64Chars[(b >> 6) & 0x3F] : '=';
        result += (i + 2 < len) ? kB64Chars[b & 0x3F]        : '=';
    }
    return result;
}

std::vector<uint8_t> base64Decode(const std::string& b64) {
    static const int kDecTable[256] = {
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,62,-1,-1,-1,63,
        52,53,54,55,56,57,58,59,60,61,-1,-1,-1, 0,-1,-1,
        -1, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9,10,11,12,13,14,
        15,16,17,18,19,20,21,22,23,24,25,-1,-1,-1,-1,-1,
        -1,26,27,28,29,30,31,32,33,34,35,36,37,38,39,40,
        41,42,43,44,45,46,47,48,49,50,51,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
        -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1
    };
    std::vector<uint8_t> result;
    result.reserve((b64.size() / 4) * 3);
    uint32_t buf = 0;
    int bits = 0;
    for (unsigned char c : b64) {
        if (c == '=') break;
        int v = kDecTable[c];
        if (v < 0) continue;
        buf = (buf << 6) | (uint32_t)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            result.push_back((uint8_t)((buf >> bits) & 0xFF));
        }
    }
    return result;
}

std::string bytesToHex(const uint8_t* data, size_t len) {
    static const char kHex[] = "0123456789abcdef";
    std::string result(len * 2, '\0');
    for (size_t i = 0; i < len; ++i) {
        result[2*i]   = kHex[(data[i] >> 4) & 0xF];
        result[2*i+1] = kHex[data[i] & 0xF];
    }
    return result;
}

// ============================================================================
// SHA-256 via Windows BCrypt (for session token hashing)
// ============================================================================
std::string sha256Hex(const std::string& input) {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    NTSTATUS status = BCryptOpenAlgorithmProvider(
        &hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0
    );
    if (!BCRYPT_SUCCESS(status))
        throw std::runtime_error("BCryptOpenAlgorithmProvider(SHA256) failed: " + std::to_string(status));

    BCRYPT_HASH_HANDLE hHash = nullptr;
    DWORD hashObjSize = 0, cbResult = 0;
    status = BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH,
                               (PUCHAR)&hashObjSize, sizeof(DWORD), &cbResult, 0);
    if (!BCRYPT_SUCCESS(status)) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        throw std::runtime_error("BCryptGetProperty(OBJECT_LENGTH) failed");
    }

    std::vector<uint8_t> hashObj(hashObjSize);
    status = BCryptCreateHash(hAlg, &hHash, hashObj.data(), hashObjSize, nullptr, 0, 0);
    if (!BCRYPT_SUCCESS(status)) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        throw std::runtime_error("BCryptCreateHash failed");
    }

    status = BCryptHashData(hHash,
                            (PUCHAR)input.data(), (ULONG)input.size(),
                            0);
    if (!BCRYPT_SUCCESS(status)) {
        BCryptDestroyHash(hHash);
        BCryptCloseAlgorithmProvider(hAlg, 0);
        throw std::runtime_error("BCryptHashData failed");
    }

    uint8_t digest[32];
    status = BCryptFinishHash(hHash, digest, 32, 0);
    BCryptDestroyHash(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);

    if (!BCRYPT_SUCCESS(status))
        throw std::runtime_error("BCryptFinishHash failed");

    return bytesToHex(digest, 32);
}

// ============================================================================
// PBKDF2-SHA256 via Windows BCrypt API
// ============================================================================
static constexpr int kSaltBytes = 16;
static constexpr int kKeyBytes  = 32;

// New format: "pbkdf2-sha256$<iterations>$<b64_salt>$<b64_key>"  (no leading $)
// Legacy fmt: "$pbkdf2-sha256$100000$<b64_salt>$<b64_key>"       (leading $)

std::string hashPassword(const std::string& password) {
    // 1. Generate random salt
    uint8_t salt[kSaltBytes];
    NTSTATUS status = BCryptGenRandom(
        nullptr,
        salt, kSaltBytes,
        BCRYPT_USE_SYSTEM_PREFERRED_RNG
    );
    if (!BCRYPT_SUCCESS(status)) {
        throw std::runtime_error("BCryptGenRandom failed: " + std::to_string(status));
    }

    // 2. Open HMAC-SHA256 algorithm provider
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    status = BCryptOpenAlgorithmProvider(
        &hAlg, BCRYPT_SHA256_ALGORITHM, nullptr,
        BCRYPT_ALG_HANDLE_HMAC_FLAG
    );
    if (!BCRYPT_SUCCESS(status)) {
        throw std::runtime_error("BCryptOpenAlgorithmProvider(SHA256/HMAC) failed: " + std::to_string(status));
    }

    // 3. Derive key via PBKDF2
    uint8_t key[kKeyBytes];
    status = BCryptDeriveKeyPBKDF2(
        hAlg,
        (PUCHAR)password.data(), (ULONG)password.size(),
        salt, kSaltBytes,
        kCurrentIterations,
        key, kKeyBytes,
        0
    );
    BCryptCloseAlgorithmProvider(hAlg, 0);

    if (!BCRYPT_SUCCESS(status)) {
        throw std::runtime_error("BCryptDeriveKeyPBKDF2 failed: " + std::to_string(status));
    }

    // 4. Build stored hash string (new format, no leading $):
    //    "pbkdf2-sha256$600000$<b64_salt>$<b64_key>"
    return "pbkdf2-sha256$"
         + std::to_string(kCurrentIterations)
         + "$"
         + base64Encode(salt, kSaltBytes)
         + "$"
         + base64Encode(key, kKeyBytes);
}

// Parse stored hash and derive key for verification.
// Returns false on any parse/crypto error.
bool verifyPassword(const std::string& password, const std::string& storedHash) {
    // Detect format and extract: iterations, b64_salt, b64_key
    int iterations = 0;
    std::string b64Salt, b64Key;

    static const std::string kNewPrefix   = "pbkdf2-sha256$";
    static const std::string kLegacyPrefix = "$pbkdf2-sha256$100000$";

    if (storedHash.size() > kNewPrefix.size() &&
        storedHash.substr(0, kNewPrefix.size()) == kNewPrefix) {
        // New format: "pbkdf2-sha256$<iter>$<b64salt>$<b64key>"
        std::string rest = storedHash.substr(kNewPrefix.size());
        size_t s1 = rest.find('$');
        if (s1 == std::string::npos) return false;
        try { iterations = std::stoi(rest.substr(0, s1)); } catch (...) { return false; }
        rest = rest.substr(s1 + 1);
        size_t s2 = rest.find('$');
        if (s2 == std::string::npos) return false;
        b64Salt = rest.substr(0, s2);
        b64Key  = rest.substr(s2 + 1);
    } else if (storedHash.size() > kLegacyPrefix.size() &&
               storedHash.substr(0, kLegacyPrefix.size()) == kLegacyPrefix) {
        // Legacy format: "$pbkdf2-sha256$100000$<b64salt>$<b64key>"
        iterations = kLegacyIterations;
        std::string rest = storedHash.substr(kLegacyPrefix.size());
        size_t sep = rest.find('$');
        if (sep == std::string::npos) return false;
        b64Salt = rest.substr(0, sep);
        b64Key  = rest.substr(sep + 1);
    } else {
        return false; // unknown format
    }

    // Clamp iterations to safe range
    if (iterations < 10000 || iterations > 5000000) return false;

    auto salt = base64Decode(b64Salt);
    auto expectedKey = base64Decode(b64Key);
    if (salt.empty() || expectedKey.empty()) return false;

    // Re-derive
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    NTSTATUS status = BCryptOpenAlgorithmProvider(
        &hAlg, BCRYPT_SHA256_ALGORITHM, nullptr,
        BCRYPT_ALG_HANDLE_HMAC_FLAG
    );
    if (!BCRYPT_SUCCESS(status)) return false;

    std::vector<uint8_t> derivedKey(expectedKey.size());
    status = BCryptDeriveKeyPBKDF2(
        hAlg,
        (PUCHAR)password.data(), (ULONG)password.size(),
        salt.data(), (ULONG)salt.size(),
        (ULONGLONG)iterations,
        derivedKey.data(), (ULONG)derivedKey.size(),
        0
    );
    BCryptCloseAlgorithmProvider(hAlg, 0);

    if (!BCRYPT_SUCCESS(status)) return false;

    // Constant-time comparison
    if (derivedKey.size() != expectedKey.size()) return false;
    uint8_t diff = 0;
    for (size_t i = 0; i < derivedKey.size(); ++i) {
        diff |= derivedKey[i] ^ expectedKey[i];
    }
    return diff == 0;
}

bool needsRehash(const std::string& storedHash) {
    // Legacy format always needs rehash
    static const std::string kLegacyPrefix = "$pbkdf2-sha256$100000$";
    if (storedHash.size() > kLegacyPrefix.size() &&
        storedHash.substr(0, kLegacyPrefix.size()) == kLegacyPrefix)
        return true;

    // New format: check iteration count
    static const std::string kNewPrefix = "pbkdf2-sha256$";
    if (storedHash.size() > kNewPrefix.size() &&
        storedHash.substr(0, kNewPrefix.size()) == kNewPrefix) {
        std::string rest = storedHash.substr(kNewPrefix.size());
        size_t s1 = rest.find('$');
        if (s1 != std::string::npos) {
            try {
                int iter = std::stoi(rest.substr(0, s1));
                return iter < kCurrentIterations;
            } catch (...) {}
        }
    }
    return true; // unknown format → needs rehash
}

std::string generateSessionToken() {
    uint8_t buf[32];
    NTSTATUS status = BCryptGenRandom(
        nullptr, buf, 32,
        BCRYPT_USE_SYSTEM_PREFERRED_RNG
    );
    if (!BCRYPT_SUCCESS(status)) {
        throw std::runtime_error("BCryptGenRandom failed for session token: " + std::to_string(status));
    }
    return bytesToHex(buf, 32);
}

} // namespace marketsim::auth
