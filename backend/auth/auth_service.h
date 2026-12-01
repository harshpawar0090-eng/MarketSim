#pragma once
// backend/auth/auth_service.h
//
// Authentication service: account setup, login, logout, session validation.
// Single-user application: only one app_user row (id=1) is allowed.

#include "../db/database.h"

#include <cstdint>
#include <optional>
#include <string>

namespace marketsim::auth {

struct UserRecord {
    int64_t     id;
    std::string username;
    std::string email;
    std::string passwordHash;
    int64_t     createdAt;   // Unix epoch seconds
    bool        isActive;
};

struct SessionRecord {
    std::string token;        // 64-char hex
    int64_t     userId;
    int64_t     createdAt;    // Unix epoch seconds
    int64_t     expiresAt;    // Unix epoch seconds
    bool        revoked;
};

class AuthService {
public:
    /// Session lifetime: 24 hours.
    static constexpr int64_t kSessionLifetimeSeconds = 24 * 60 * 60;

    /// Returns true if an app_user row already exists.
    bool isSetupComplete(db::Database& db) const;

    /// Creates the single application user.
    /// Throws std::runtime_error if a user already exists.
    UserRecord createUser(db::Database& db,
                          const std::string& username,
                          const std::string& email,
                          const std::string& password);

    /// Authenticates a user and creates a session.
    /// Returns nullopt if credentials are invalid.
    std::optional<SessionRecord> login(db::Database& db,
                                       const std::string& username,
                                       const std::string& password);

    /// Revokes a session token.  Returns true if the session was found and revoked.
    bool logout(db::Database& db, const std::string& token);

    /// Validates a session token: not revoked and not expired.
    /// Returns the associated UserRecord if valid, nullopt otherwise.
    std::optional<UserRecord> validateSession(db::Database& db, const std::string& token) const;

    /// Removes expired and revoked sessions.  Call periodically.
    void cleanExpiredSessions(db::Database& db);
};

} // namespace marketsim::auth
