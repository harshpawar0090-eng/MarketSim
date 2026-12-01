#pragma once
// backend/auth/crypto.h
//
// Password hashing and session token utilities using the Windows BCrypt API.
//
// PBKDF2-SHA256: iterations configurable, default 600,000.
// Hash stored as: "pbkdf2-sha256$<iterations>$<base64_salt>$<base64_hash>"
// Legacy hashes (prefix "$pbkdf2-sha256$100000$") are detected and migrated on login.
//
// Session token: 64-char hex string (32 random bytes via BCryptGenRandom).
// Session token storage: SHA-256 of the raw token is stored in DB, raw token
// returned to client only once. Token verification: hash the bearer token and
// compare against stored hash.
//
// Link: target_link_libraries(... bcrypt)
// MinGW ships bcrypt.dll in Windows system directory; no extra install needed.

#include <cstdint>
#include <string>
#include <vector>

namespace marketsim::auth {

// ----------------------------------------------------------------------------
// Base64 helpers (standard RFC 4648, no line wrapping)
// ----------------------------------------------------------------------------
std::string base64Encode(const uint8_t* data, size_t len);
std::vector<uint8_t> base64Decode(const std::string& b64);

// ----------------------------------------------------------------------------
// Hex helpers
// ----------------------------------------------------------------------------
std::string bytesToHex(const uint8_t* data, size_t len);

// ----------------------------------------------------------------------------
// SHA-256 (via Windows BCrypt API)
// ----------------------------------------------------------------------------

/// Compute SHA-256 of input, return as 64-char lowercase hex string.
/// Used for hashing session tokens before database storage.
/// Throws std::runtime_error on BCrypt failure.
std::string sha256Hex(const std::string& input);

// ----------------------------------------------------------------------------
// Password hashing (PBKDF2-SHA256 via Windows BCrypt API)
// ----------------------------------------------------------------------------

/// Current work factor: 600,000 PBKDF2-SHA256 iterations.
static constexpr int kCurrentIterations = 600000;
/// Legacy work factor (supported for migration): 100,000 iterations.
static constexpr int kLegacyIterations  = 100000;

/// Hash a plaintext password into a stored hash string.
/// Generates a fresh 16-byte random salt each call.
/// Format: "pbkdf2-sha256$<iterations>$<base64_salt>$<base64_hash>"
/// (note: no leading '$' in the new format)
/// Throws std::runtime_error on BCrypt failure.
std::string hashPassword(const std::string& password);

/// Verify a plaintext password against a stored hash string.
/// Supports both new format ("pbkdf2-sha256$<iter>$...") and
/// legacy format ("$pbkdf2-sha256$100000$...").
/// Returns true if the password matches, false otherwise.
/// Constant-time comparison used to prevent timing attacks.
/// Does NOT throw; returns false for malformed hash strings.
bool verifyPassword(const std::string& password, const std::string& storedHash);

/// Returns true if the stored hash uses a legacy/outdated work factor.
/// When true, the caller should re-hash the password and update the DB.
bool needsRehash(const std::string& storedHash);

// ----------------------------------------------------------------------------
// Session token generation
// ----------------------------------------------------------------------------

/// Generate a cryptographically random 64-char hex session token.
/// Uses BCryptGenRandom with BCRYPT_USE_SYSTEM_PREFERRED_RNG.
/// Throws std::runtime_error on BCrypt failure.
std::string generateSessionToken();

} // namespace marketsim::auth
